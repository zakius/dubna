// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/contextual_identities/contextual_identities_api.h"

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/stringprintf.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/containers/container.h"
#include "chrome/browser/containers/containers_service.h"
#include "chrome/browser/containers/containers_service_factory.h"
#include "chrome/browser/extensions/firefox_cookie_store.h"
#include "chrome/browser/profiles/profile.h"
#include "extensions/browser/api/cookies/firefox_cookie_stores.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/firefox_content_script_stores.h"
#include "extensions/common/event_args.h"
#include "third_party/skia/include/core/SkColor.h"

namespace extensions {

namespace {

constexpr char kOnCreated[] = "contextualIdentities.onCreated";
constexpr char kOnUpdated[] = "contextualIdentities.onUpdated";
constexpr char kOnRemoved[] = "contextualIdentities.onRemoved";

// Firefox's messages.
constexpr char kIdentitiesDisabled[] =
    "Contextual identities are currently disabled";
constexpr char kInvalidIdentity[] = "Invalid contextual identity: ";
constexpr char kInvalidIcon[] = "Invalid icon * for container";
constexpr char kInvalidColor[] = "Invalid color name * for container";
constexpr char kDuplicateIdentity[] = "Duplicate contextual identity: ";
constexpr char kInvalidPosition[] = "Moving to invalid position *";
// Firefox's message for an error of its own code, which is what an add-on
// sees when ContextualIdentityService refuses a name of only whitespace.
constexpr char kUnexpectedError[] = "An unexpected error occurred";

containers::ContainersService* ServiceFor(content::BrowserContext* context) {
  return containers::ContainersServiceFactory::GetForProfile(
      Profile::FromBrowserContext(context)->GetOriginalProfile());
}

// A container the user lists, a temporary one, which is never listed, or one
// that sync deleted while the user decides, whose tabs stay open.
// ContainersService::Get() also finds a container the user deleted, until its
// storage goes at the next start: add-ons no longer see it.
std::optional<containers::Container> LiveContainer(
    containers::ContainersService* service,
    std::string_view id) {
  for (const containers::Container& container : service->GetContainers()) {
    if (container.id == id) {
      return container;
    }
  }
  if (id.starts_with(containers::kTemporaryIdPrefix) ||
      service->IsSyncDeleted(id)) {
    return service->Get(id);
  }
  return std::nullopt;
}

// For contentScripts.register()'s cookieStoreId and the cookies API's
// container stores: the containers that contextualIdentities.get() finds.
bool HasContainer(content::BrowserContext* context, std::string_view id) {
  containers::ContainersService* service = ServiceFor(context);
  return service && LiveContainer(service, id).has_value();
}

// For the cookies API's container stores: what it writes there goes with the
// container.
void MarkUsed(content::BrowserContext* context, std::string_view id) {
  if (containers::ContainersService* service = ServiceFor(context)) {
    service->MarkUsed(id);
  }
}

// Firefox's ContextualIdentity.
base::DictValue Identity(const containers::Container& container) {
  SkColor color = container.color_value();
  return base::DictValue()
      .Set("name", container.name)
      .Set("icon", container.icon)
      // Firefox's own resource URL, which add-ons read the icon name from or
      // show the icon with. Only Firefox loads it.
      .Set("iconUrl", base::StrCat({"resource://usercontext-content/",
                                    container.icon, ".svg"}))
      .Set("color", container.color)
      .Set("colorCode",
           base::StringPrintf("#%02x%02x%02x", SkColorGetR(color),
                              SkColorGetG(color), SkColorGetB(color)))
      .Set("cookieStoreId",
           base::StrCat({kFirefoxContainerPrefix, container.id}));
}

bool SameLook(const containers::Container& a, const containers::Container& b) {
  return a.name == b.name && a.icon == b.icon && a.color == b.color;
}

const containers::Container* Find(
    const std::vector<containers::Container>& list,
    const std::string& id) {
  for (const containers::Container& container : list) {
    if (container.id == id) {
      return &container;
    }
  }
  return nullptr;
}

// The container of `cookie_store_id` in the user's `list`, as Firefox's
// getContainerForCookieStoreId() finds it among its public containers.
containers::Container* Listed(std::vector<containers::Container>& list,
                              std::string_view cookie_store_id) {
  std::optional<std::string> id =
      ContainerOfFirefoxCookieStore(cookie_store_id);
  if (!id) {
    return nullptr;
  }
  for (containers::Container& container : list) {
    if (container.id == *id) {
      return &container;
    }
  }
  return nullptr;
}

bool IsBlank(std::string_view name) {
  return base::TrimWhitespaceASCII(name, base::TRIM_ALL).empty();
}

}  // namespace

ContextualIdentitiesAPI::ContextualIdentitiesAPI(
    content::BrowserContext* context)
    : profile_(Profile::FromBrowserContext(context)) {
  firefox_content_scripts::SetHasContainer(&HasContainer);
  firefox_cookie_stores::SetMarkUsed(&MarkUsed);
  containers::ContainersService* service = ServiceFor(context);
  if (service) {
    last_containers_ = service->GetContainers();
    observation_.Observe(service);
  }
}

ContextualIdentitiesAPI::~ContextualIdentitiesAPI() = default;

// static
BrowserContextKeyedAPIFactory<ContextualIdentitiesAPI>*
ContextualIdentitiesAPI::GetFactoryInstance() {
  static base::NoDestructor<
      BrowserContextKeyedAPIFactory<ContextualIdentitiesAPI>>
      factory;
  return factory.get();
}

void ContextualIdentitiesAPI::OnContainersChanged() {
  std::vector<containers::Container> containers =
      observation_.GetSource()->GetContainers();
  for (const containers::Container& old : last_containers_) {
    if (!Find(containers, old.id)) {
      Dispatch(kOnRemoved, old);
    }
  }
  for (const containers::Container& container : containers) {
    const containers::Container* old = Find(last_containers_, container.id);
    if (!old) {
      Dispatch(kOnCreated, container);
    } else if (!SameLook(*old, container)) {
      Dispatch(kOnUpdated, container);
    }
  }
  last_containers_ = std::move(containers);
}

void ContextualIdentitiesAPI::Dispatch(const char* event_name,
                                       const containers::Container& container) {
  EventRouter* router = EventRouter::Get(profile_);
  if (!router || !router->HasEventListener(event_name)) {
    return;
  }
  base::ListValue args;
  args.Append(base::DictValue().Set("contextualIdentity", Identity(container)));
  // A stub histogram value, as theme.onUpdated's: one of our own could clash
  // with the upstreams' additions to that enum, and UNKNOWN fails a DCHECK.
  router->BroadcastEvent(
      std::make_unique<Event>(
          events::FOR_TEST, event_name,
          base::MakeRefCounted<EventArgs>(std::move(args))));
}

template <>
void BrowserContextKeyedAPIFactory<
    ContextualIdentitiesAPI>::DeclareFactoryDependencies() {
  DependsOn(ExtensionsBrowserClient::Get()->GetExtensionSystemFactory());
  DependsOn(EventRouterFactory::GetInstance());
  DependsOn(containers::ContainersServiceFactory::GetInstance());
}

ExtensionFunction::ResponseAction ContextualIdentitiesQueryFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const std::string* name = args()[0].GetDict().FindString("name");
  containers::ContainersService* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  base::ListValue identities;
  for (const containers::Container& container : service->GetContainers()) {
    if (!name || *name == container.name) {
      identities.Append(Identity(container));
    }
  }
  return RespondNow(WithArguments(std::move(identities)));
}

ExtensionFunction::ResponseAction ContextualIdentitiesGetFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_string());
  const std::string& cookie_store_id = args()[0].GetString();
  containers::ContainersService* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::optional<std::string> id =
      ContainerOfFirefoxCookieStore(cookie_store_id);
  std::optional<containers::Container> container =
      id ? LiveContainer(service, *id) : std::nullopt;
  if (!container) {
    return RespondNow(Error(base::StrCat({kInvalidIdentity, cookie_store_id})));
  }
  return RespondNow(WithArguments(Identity(*container)));
}

ExtensionFunction::ResponseAction ContextualIdentitiesCreateFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const base::DictValue& details = args()[0].GetDict();
  const std::string* name = details.FindString("name");
  const std::string* color = details.FindString("color");
  const std::string* icon = details.FindString("icon");
  EXTENSION_FUNCTION_VALIDATE(name && color && icon);
  containers::ContainersService* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  if (!containers::Container::IsKnownIcon(*icon)) {
    return RespondNow(Error(kInvalidIcon, *icon));
  }
  if (!containers::Container::IsKnownColor(*color)) {
    return RespondNow(Error(kInvalidColor, *color));
  }
  if (IsBlank(*name)) {
    return RespondNow(Error(kUnexpectedError));
  }
  // A new id as Settings gives one.
  containers::Container container{
      .id = base::Uuid::GenerateRandomV4().AsLowercaseString(),
      .name = *name,
      .icon = *icon,
      .color = *color};
  std::vector<containers::Container> list = service->GetContainers();
  list.push_back(container);
  service->SetContainers(list);
  return RespondNow(WithArguments(Identity(container)));
}

ExtensionFunction::ResponseAction ContextualIdentitiesUpdateFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(args().size() >= 2 && args()[0].is_string() &&
                              args()[1].is_dict());
  const std::string& cookie_store_id = args()[0].GetString();
  const base::DictValue& details = args()[1].GetDict();
  containers::ContainersService* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::vector<containers::Container> list = service->GetContainers();
  containers::Container* container = Listed(list, cookie_store_id);
  if (!container) {
    return RespondNow(Error(base::StrCat({kInvalidIdentity, cookie_store_id})));
  }
  // In Firefox's order of checks.
  if (const std::string* name = details.FindString("name")) {
    container->name = *name;
  }
  if (const std::string* color = details.FindString("color")) {
    if (!containers::Container::IsKnownColor(*color)) {
      return RespondNow(Error(kInvalidColor, *color));
    }
    container->color = *color;
  }
  if (const std::string* icon = details.FindString("icon")) {
    if (!containers::Container::IsKnownIcon(*icon)) {
      return RespondNow(Error(kInvalidIcon, *icon));
    }
    container->icon = *icon;
  }
  if (IsBlank(container->name)) {
    return RespondNow(Error(kUnexpectedError));
  }
  base::DictValue identity = Identity(*container);
  service->SetContainers(list);
  return RespondNow(WithArguments(std::move(identity)));
}

ExtensionFunction::ResponseAction ContextualIdentitiesMoveFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(args().size() >= 2 && args()[1].is_int());
  std::vector<std::string> cookie_store_ids;
  if (args()[0].is_string()) {
    cookie_store_ids.push_back(args()[0].GetString());
  } else {
    EXTENSION_FUNCTION_VALIDATE(args()[0].is_list());
    for (const base::Value& value : args()[0].GetList()) {
      EXTENSION_FUNCTION_VALIDATE(value.is_string());
      cookie_store_ids.push_back(value.GetString());
    }
  }
  int position = args()[1].GetInt();
  containers::ContainersService* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  if (cookie_store_ids.empty()) {
    return RespondNow(NoArguments());
  }
  std::vector<containers::Container> list = service->GetContainers();
  int last = static_cast<int>(list.size()) -
             static_cast<int>(cookie_store_ids.size());
  if (position < -1 || position > last) {
    return RespondNow(
        Error(kInvalidPosition, base::NumberToString(position)));
  }
  std::set<std::string> seen;
  std::set<std::string> moving;
  for (const std::string& cookie_store_id : cookie_store_ids) {
    if (!seen.insert(cookie_store_id).second) {
      return RespondNow(
          Error(base::StrCat({kDuplicateIdentity, cookie_store_id})));
    }
    containers::Container* container = Listed(list, cookie_store_id);
    if (!container) {
      return RespondNow(
          Error(base::StrCat({kInvalidIdentity, cookie_store_id})));
    }
    moving.insert(container->id);
  }
  // As Firefox's store moves them: in the user's order, not the call's, to
  // `position` among the others.
  std::vector<containers::Container> moved;
  std::vector<containers::Container> others;
  for (containers::Container& container : list) {
    if (moving.contains(container.id)) {
      moved.push_back(std::move(container));
    } else {
      others.push_back(std::move(container));
    }
  }
  size_t at = position == -1 ? others.size() : static_cast<size_t>(position);
  others.insert(others.begin() + at, moved.begin(), moved.end());
  service->SetContainers(others);
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction ContextualIdentitiesRemoveFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_string());
  const std::string& cookie_store_id = args()[0].GetString();
  containers::ContainersService* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::vector<containers::Container> list = service->GetContainers();
  containers::Container* container = Listed(list, cookie_store_id);
  if (!container) {
    return RespondNow(Error(base::StrCat({kInvalidIdentity, cookie_store_id})));
  }
  base::DictValue identity = Identity(*container);
  std::string id = container->id;
  std::erase_if(list, [&id](const containers::Container& other) {
    return other.id == id;
  });
  service->SetContainers(list);
  return RespondNow(WithArguments(std::move(identity)));
}

}  // namespace extensions
