// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/contextual_identities/contextual_identities_api.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/uuid.h"
#include "base/values.h"
#include "chrome/browser/containers/container.h"
#include "chrome/browser/containers/containers_manager.h"
#include "chrome/browser/containers/containers_manager_factory.h"
#include "chrome/browser/containers/traffic_control.h"
#include "chrome/browser/extensions/api/contextual_identities/firefox_container_icons.h"
#include "chrome/browser/extensions/firefox_cookie_store.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "extensions/browser/api/cookies/firefox_cookie_stores.h"
#include "extensions/browser/event_router.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/firefox_content_script_stores.h"
#include "extensions/common/event_args.h"

namespace extensions {

namespace {

constexpr char kOnCreated[] = "contextualIdentities.onCreated";
constexpr char kOnUpdated[] = "contextualIdentities.onUpdated";
constexpr char kOnRemoved[] = "contextualIdentities.onRemoved";
constexpr char kOnSiteAssociationChanged[] =
    "contextualIdentities.onSiteAssociationChanged";

// Firefox's container colors, in its order, with their codes. `kept` is the
// name a container keeps it under: Firefox's name before 153, which Settings,
// tennessine and Multi-Account Containers' sync use.
struct Color {
  const char* name;
  const char* code;
  const char* kept;
};
constexpr Color kColors[] = {
    {"gray", "#949297", "toolbar"},  {"yellow", "#f3a81e", "yellow"},
    {"orange", "#f4682c", "orange"}, {"red", "#ed566e", "red"},
    {"pink", "#db54bf", "pink"},     {"purple", "#b864ee", "purple"},
    {"violet", "#764edd", "violet"}, {"blue", "#455fe7", "blue"},
    {"cyan", "#10a4ca", "turquoise"}, {"green", "#008865", "green"},
};

// The color that `name` names: Firefox's name, or the one a container keeps,
// which is also Firefox's old name ("turquoise" for cyan).
const Color* FindColor(std::string_view name) {
  for (const Color& color : kColors) {
    if (name == color.name || name == color.kept) {
      return &color;
    }
  }
  return nullptr;
}

// The color of `container`: gray for a name it doesn't know, as the browser
// draws it.
const Color& ColorOf(const containers::Container& container) {
  const Color* color = FindColor(container.color);
  return color ? *color : kColors[0];
}

// Firefox's messages.
constexpr char kIdentitiesDisabled[] =
    "Contextual identities are currently disabled";
constexpr char kInvalidIdentity[] = "Invalid contextual identity: ";
constexpr char kInvalidIcon[] = "Invalid icon * for container";
constexpr char kInvalidColor[] = "Invalid color name * for container";
constexpr char kDuplicateIdentity[] = "Duplicate contextual identity: ";
constexpr char kInvalidPosition[] = "Moving to invalid position *";
constexpr char kInvalidSite[] = "Invalid site: ";
// Firefox's message for an error of its own code, which is what an add-on
// sees when ContextualIdentityService refuses a name of only whitespace.
constexpr char kUnexpectedError[] = "An unexpected error occurred";

containers::ContainersManager* ServiceFor(content::BrowserContext* context) {
  return containers::ContainersManagerFactory::GetForProfile(
      Profile::FromBrowserContext(context)->GetOriginalProfile());
}

// The prefs of the user's containers and Traffic Control rules.
PrefService* PrefsFor(content::BrowserContext* context) {
  return Profile::FromBrowserContext(context)->GetOriginalProfile()->GetPrefs();
}

// The container of `cookie_store_id`: one the user lists, a temporary one,
// which is never listed, or one that sync deleted while the user decides, whose
// tabs stay open. kContainersUsed, which lists the last two, also has a
// container the user deleted, until its storage goes at the next start:
// add-ons no longer see it.
std::optional<containers::Container> LiveContainer(
    content::BrowserContext* context,
    containers::ContainersManager& service,
    std::string_view cookie_store_id) {
  for (const containers::Container& container : service.GetContainers()) {
    if (FirefoxContainerStoreId(container.id) == cookie_store_id) {
      return container;
    }
  }
  for (auto [id, value] :
       PrefsFor(context)->GetDict(containers::kContainersUsed)) {
    if ((id.starts_with(containers::kTemporaryIdPrefix) ||
         service.IsSyncDeleted(id)) &&
        FirefoxContainerStoreId(id) == cookie_store_id) {
      return service.Get(id);
    }
  }
  return std::nullopt;
}

// For the other APIs' cookieStoreId: the id of the container that
// contextualIdentities.get() finds.
std::optional<std::string> FindContainer(content::BrowserContext* context,
                                         std::string_view cookie_store_id) {
  containers::ContainersManager* service = ServiceFor(context);
  std::optional<containers::Container> container =
      service ? LiveContainer(context, *service, cookie_store_id)
              : std::nullopt;
  return container ? std::make_optional(container->id) : std::nullopt;
}

// For the cookies API's container stores: what it writes there goes with the
// container.
void MarkUsed(content::BrowserContext* context, std::string_view id) {
  if (containers::ContainersManager* service = ServiceFor(context)) {
    service->MarkUsed(id);
  }
}

// Firefox's URL of an icon, which add-ons read the icon name from or show the
// icon with (firefox_container_icons.h).
std::string IconUrl(std::string_view icon) {
  return base::StrCat({kFirefoxContainerIconUrlPrefix, icon, ".svg"});
}

// Firefox's ContextualIdentity.
base::DictValue Identity(const containers::Container& container) {
  return base::DictValue()
      .Set("name", container.name)
      .Set("icon", container.icon)
      .Set("iconUrl", IconUrl(container.icon))
      .Set("color", ColorOf(container).name)
      .Set("colorCode", ColorOf(container).code)
      .Set("cookieStoreId", FirefoxContainerStoreId(container.id));
}

// The changeInfo of onCreated, onUpdated and onRemoved.
base::DictValue IdentityChange(const containers::Container& container) {
  return base::DictValue().Set("contextualIdentity", Identity(container));
}

// Firefox's SiteAssociation.
base::DictValue Association(const std::string& site,
                            const std::string& container_id) {
  return base::DictValue()
      .Set("site", site)
      .Set("cookieStoreId", FirefoxContainerStoreId(container_id));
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
  for (containers::Container& container : list) {
    if (FirefoxContainerStoreId(container.id) == cookie_store_id) {
      return &container;
    }
  }
  return nullptr;
}

bool IsBlank(std::string_view name) {
  return base::TrimWhitespaceASCII(name, base::TRIM_ALL).empty();
}

// A rule of the Traffic Control pref.
std::optional<containers::TrafficRule> RuleOf(const base::Value& value) {
  return value.is_dict() ? containers::TrafficRule::FromDict(value.GetDict())
                         : std::nullopt;
}

// The site of `rule`, if it is a site association.
std::optional<std::string> AssociatedSite(
    const std::optional<containers::TrafficRule>& rule) {
  return rule ? containers::SiteOf(*rule) : std::nullopt;
}

// The site associations, by site: the id of the container that the site's
// first rule opens, if it is one of the user's, as Traffic Control follows
// only that rule.
std::map<std::string, std::string> Associations(
    content::BrowserContext* context,
    containers::ContainersManager& service) {
  std::map<std::string, std::string> associations;
  for (const base::Value& value :
       PrefsFor(context)->GetList(containers::kTrafficControlRules)) {
    std::optional<containers::TrafficRule> rule = RuleOf(value);
    if (std::optional<std::string> site = AssociatedSite(rule)) {
      associations.emplace(*site, rule->container);
    }
  }
  std::erase_if(associations, [&service](const auto& association) {
    return !Find(service.GetContainers(), association.second);
  });
  return associations;
}

}  // namespace

ContextualIdentitiesAPI::ContextualIdentitiesAPI(
    content::BrowserContext* context)
    : profile_(Profile::FromBrowserContext(context)) {
  firefox_content_scripts::SetFindContainer(&FindContainer);
  firefox_cookie_stores::SetMarkUsed(&MarkUsed);
  containers::ContainersManager* service = ServiceFor(context);
  if (service) {
    last_containers_ = service->GetContainers();
    observation_.Observe(service);
    last_associations_ = Associations(context, *service);
    rules_.Init(PrefsFor(context));
    rules_.Add(
        containers::kTrafficControlRules,
        base::BindRepeating(&ContextualIdentitiesAPI::OnSiteAssociationsChanged,
                            base::Unretained(this)));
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
      Dispatch(kOnRemoved, IdentityChange(old));
    }
  }
  for (const containers::Container& container : containers) {
    const containers::Container* old = Find(last_containers_, container.id);
    if (!old) {
      Dispatch(kOnCreated, IdentityChange(container));
    } else if (!SameLook(*old, container)) {
      Dispatch(kOnUpdated, IdentityChange(container));
    }
  }
  last_containers_ = std::move(containers);
  // A site association of a container that is gone goes with it.
  OnSiteAssociationsChanged();
}

void ContextualIdentitiesAPI::OnSiteAssociationsChanged() {
  std::map<std::string, std::string> associations =
      Associations(profile_, *observation_.GetSource());
  for (const auto& [site, container_id] : last_associations_) {
    if (!associations.contains(site)) {
      Dispatch(kOnSiteAssociationChanged, base::DictValue().Set("site", site));
    }
  }
  for (const auto& [site, container_id] : associations) {
    auto old = last_associations_.find(site);
    if (old == last_associations_.end() || old->second != container_id) {
      Dispatch(kOnSiteAssociationChanged, Association(site, container_id));
    }
  }
  last_associations_ = std::move(associations);
}

void ContextualIdentitiesAPI::Dispatch(const char* event_name,
                                       base::DictValue change_info) {
  EventRouter* router = EventRouter::Get(profile_);
  if (!router || !router->HasEventListener(event_name)) {
    return;
  }
  base::ListValue args;
  args.Append(std::move(change_info));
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
  DependsOn(containers::ContainersManagerFactory::GetInstance());
}

ExtensionFunction::ResponseAction ContextualIdentitiesQueryFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const std::string* name = args()[0].GetDict().FindString("name");
  containers::ContainersManager* service = ServiceFor(browser_context());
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
  containers::ContainersManager* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::optional<containers::Container> container =
      LiveContainer(browser_context(), *service, cookie_store_id);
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
  containers::ContainersManager* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  if (!containers::Container::IsKnownIcon(*icon)) {
    return RespondNow(Error(kInvalidIcon, *icon));
  }
  const Color* known_color = FindColor(*color);
  if (!known_color) {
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
      .color = known_color->kept};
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
  containers::ContainersManager* service = ServiceFor(browser_context());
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
    const Color* known_color = FindColor(*color);
    if (!known_color) {
      return RespondNow(Error(kInvalidColor, *color));
    }
    container->color = known_color->kept;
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
  containers::ContainersManager* service = ServiceFor(browser_context());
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
  containers::ContainersManager* service = ServiceFor(browser_context());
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

ExtensionFunction::ResponseAction
ContextualIdentitiesGetSupportedColorsFunction::Run() {
  base::ListValue colors;
  for (const Color& color : kColors) {
    colors.Append(
        base::DictValue().Set("color", color.name).Set("colorCode", color.code));
  }
  return RespondNow(WithArguments(std::move(colors)));
}

ExtensionFunction::ResponseAction
ContextualIdentitiesGetSupportedIconsFunction::Run() {
  base::ListValue icons;
  for (std::string_view icon : containers::kIcons) {
    icons.Append(
        base::DictValue().Set("icon", icon).Set("iconUrl", IconUrl(icon)));
  }
  return RespondNow(WithArguments(std::move(icons)));
}

ExtensionFunction::ResponseAction
ContextualIdentitiesSetSiteAssociationFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const base::DictValue& details = args()[0].GetDict();
  const std::string* site = details.FindString("site");
  const std::string* cookie_store_id = details.FindString("cookieStoreId");
  EXTENSION_FUNCTION_VALIDATE(site && cookie_store_id);
  containers::ContainersManager* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::optional<std::string> canonical = containers::CanonicalSite(*site);
  if (!canonical) {
    return RespondNow(Error(base::StrCat({kInvalidSite, *site})));
  }
  std::vector<containers::Container> list = service->GetContainers();
  containers::Container* container = Listed(list, *cookie_store_id);
  if (!container) {
    return RespondNow(
        Error(base::StrCat({kInvalidIdentity, *cookie_store_id})));
  }
  ScopedListPrefUpdate rules(PrefsFor(browser_context()),
                             containers::kTrafficControlRules);
  rules->EraseIf([&canonical](const base::Value& value) {
    return AssociatedSite(RuleOf(value)) == canonical;
  });
  // First, so that no rule of the user's for more sites comes before it:
  // Traffic Control follows the first rule that matches.
  containers::TrafficRule rule{.url_filter = "." + *canonical,
                               .container = container->id};
  rules->Insert(rules->begin(), base::Value(rule.ToDict()));
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
ContextualIdentitiesRemoveSiteAssociationFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const std::string* site = args()[0].GetDict().FindString("site");
  EXTENSION_FUNCTION_VALIDATE(site);
  if (!ServiceFor(browser_context())) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::optional<std::string> canonical = containers::CanonicalSite(*site);
  if (!canonical) {
    return RespondNow(Error(base::StrCat({kInvalidSite, *site})));
  }
  ScopedListPrefUpdate(PrefsFor(browser_context()),
                       containers::kTrafficControlRules)
      ->EraseIf([&canonical](const base::Value& value) {
        return AssociatedSite(RuleOf(value)) == canonical;
      });
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction
ContextualIdentitiesGetSiteAssociationFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const std::string* site = args()[0].GetDict().FindString("site");
  EXTENSION_FUNCTION_VALIDATE(site);
  containers::ContainersManager* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::optional<std::string> canonical = containers::CanonicalSite(*site);
  if (!canonical) {
    return RespondNow(Error(base::StrCat({kInvalidSite, *site})));
  }
  std::map<std::string, std::string> associations =
      Associations(browser_context(), *service);
  auto association = associations.find(*canonical);
  if (association == associations.end()) {
    return RespondNow(WithArguments(base::Value()));
  }
  return RespondNow(
      WithArguments(Association(association->first, association->second)));
}

ExtensionFunction::ResponseAction
ContextualIdentitiesQuerySiteAssociationsFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(!args().empty() && args()[0].is_dict());
  const std::string* cookie_store_id =
      args()[0].GetDict().FindString("cookieStoreId");
  containers::ContainersManager* service = ServiceFor(browser_context());
  if (!service) {
    return RespondNow(Error(kIdentitiesDisabled));
  }
  std::vector<containers::Container> list = service->GetContainers();
  const containers::Container* container =
      cookie_store_id ? Listed(list, *cookie_store_id) : nullptr;
  if (cookie_store_id && !container) {
    return RespondNow(
        Error(base::StrCat({kInvalidIdentity, *cookie_store_id})));
  }
  base::ListValue associations;
  for (const auto& [site, container_id] :
       Associations(browser_context(), *service)) {
    if (!container || container->id == container_id) {
      associations.Append(Association(site, container_id));
    }
  }
  return RespondNow(WithArguments(std::move(associations)));
}

}  // namespace extensions
