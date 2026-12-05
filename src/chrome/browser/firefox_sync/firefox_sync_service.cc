// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/firefox_sync/firefox_sync_service.h"

#include <algorithm>
#include <utility>
#include <vector>

#include "base/barrier_closure.h"
#include "base/base64.h"
#include "base/compiler_specific.h"
#include "base/environment.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/native_library.h"
#include "base/no_destructor.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/synchronization/waitable_event.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "build/build_config.h"
#include "chrome/browser/autofill/personal_data_manager_factory.h"
#include "chrome/browser/bookmarks/bookmark_model_factory.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/firefox_sync/autofill_adapter.h"
#include "chrome/browser/firefox_sync/bookmarks_adapter.h"
#include "chrome/browser/firefox_sync/containers_adapter.h"
#include "chrome/browser/firefox_sync/firefox_sync_platform.h"
#include "chrome/browser/firefox_sync/history_adapter.h"
#include "chrome/browser/firefox_sync/passwords_adapter.h"
#include "chrome/browser/firefox_sync/remote_tabs.h"
#include "chrome/browser/history/history_service_factory.h"
#include "chrome/browser/password_manager/factories/profile_password_store_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/grit/oganesson_strings.h"
#include "components/history/core/common/pref_names.h"
#include "components/autofill/core/browser/data_manager/personal_data_manager.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/os_crypt/async/browser/os_crypt_async.h"
#include "components/os_crypt/async/common/encryptor.h"
#include "components/pref_registry/pref_registry_syncable.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/scoped_user_pref_update.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "net/base/net_errors.h"
#include "net/base/url_util.h"
#include "net/http/http_response_headers.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "url/gurl.h"
#include "url/origin.h"


namespace firefox_sync {

namespace {

constexpr char kEmailPref[] = "oganesson.firefox_sync.email";
// The account's display name and its picture's URL (empty for Mozilla's
// default picture), from the profile server.
constexpr char kNamePref[] = "oganesson.firefox_sync.name";
constexpr char kAvatarUrlPref[] = "oganesson.firefox_sync.avatar_url";
// The other devices' tabs from the last sync, shown from startup on: until
// a sync sets them, History would offer Chromium's Google sign-in instead.
constexpr char kRemoteTabsPref[] = "oganesson.firefox_sync.remote_tabs";
// The account's other devices from the last sync, for send menus from
// startup on.
constexpr char kDevicesPref[] = "oganesson.firefox_sync.devices";
constexpr char kSecretsPref[] = "oganesson.firefox_sync.secrets";
constexpr char kLastSyncPref[] = "oganesson.firefox_sync.last_sync";
constexpr char kDisabledTypesPref[] = "oganesson.firefox_sync.disabled_types";
// The accounts server's origin; empty until the user sets one.
constexpr char kServerPref[] = "oganesson.firefox_sync.server";
// A self-hosted sync storage server's URL; empty for the accounts server's.
constexpr char kSyncServerPref[] = "oganesson.firefox_sync.sync_server";
constexpr char kMozillaServer[] = "https://accounts.firefox.com";
// How often to fetch the tabs and close requests other devices sent, in
// minutes; 0 for only with each sync. They wait on the accounts server for
// up to 28 days, so a later fetch loses none.
constexpr char kReceiveIntervalPref[] = "oganesson.firefox_sync.receive_interval";
constexpr int kReceiveIntervals[] = {0, 15, 30, 60};
// PollCommands does nothing for this long after the last fetch: windows can
// come to the front many times a minute.
constexpr base::TimeDelta kMinPollInterval = base::Minutes(1);

// The types Firefox Sync has and application-services has engines for, by
// Sync collection name, in settings order. `supported` ones have a browser
// adapter and a library engine; the rest are shown, switched off.
struct DataType {
  const char* name;
  int label_id;
  bool supported;
};
constexpr DataType kTypes[] = {
    {"passwords", IDS_FIREFOX_SYNC_TYPE_PASSWORDS, true},
    {"bookmarks", IDS_FIREFOX_SYNC_TYPE_BOOKMARKS, true},
    {"history", IDS_FIREFOX_SYNC_TYPE_HISTORY, true},
    {"tabs", IDS_FIREFOX_SYNC_TYPE_TABS, true},
    {"addresses", IDS_FIREFOX_SYNC_TYPE_ADDRESSES, true},
    {"creditcards", IDS_FIREFOX_SYNC_TYPE_PAYMENT_METHODS, true},
    // Multi-Account Containers' add-on data, when the browser has containers.
    {"extension-storage", IDS_FIREFOX_SYNC_TYPE_CONTAINERS, true},
};

constexpr base::TimeDelta kSyncInterval = base::Minutes(30);
constexpr size_t kMaxAvatarSize = 4 * 1024 * 1024;
constexpr base::TimeDelta kStartupDelay = base::Seconds(20);
constexpr base::TimeDelta kLocalChangeDelay = base::Seconds(30);

constexpr net::NetworkTrafficAnnotationTag kTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("oganesson_firefox_sync", R"(
      semantics {
        sender: "Firefox Sync"
        description:
          "Signs in to the user's Mozilla account and syncs saved passwords, "
          "bookmarks, history, open tabs, addresses, payment methods and "
          "containers with Firefox Sync servers, end-to-end encrypted, and "
          "sends tabs to the account's "
          "other devices and receives theirs."
        trigger: "The user signed in to Firefox Sync in settings."
        data: "Mozilla account tokens and encrypted password, bookmark, "
              "history, tab, address and payment card records."
        destination: OTHER
      }
      policy {
        cookies_allowed: NO
        setting: "Sign out of Firefox Sync in Settings, Sync."
        policy_exception_justification: "Not implemented."
      })");

// The library's C API; see rust/oganesson_sync/src/lib.rs.
using HttpSetFn = void (*)(void* out, const char* response_json);
using HttpFn = void (*)(void* ctx,
                        const char* request_json,
                        void* out,
                        HttpSetFn set);
struct Library {
  void (*init)(HttpFn http, const char* device_name, bool mobile);
  char* (*call)(void* ctx, const char* method, const char* args);
  void (*free)(char* result);
};

void HttpCallback(void* ctx,
                  const char* request_json,
                  void* out,
                  HttpSetFn set);

// Why the library didn't load, for the settings page.
std::string& LoadError() {
  static base::NoDestructor<std::string> error;
  return *error;
}

// Loads the Sync library from where the platform has it. Blocks. Calls
// into the library are indirect calls CFI can't check, hence
// DISABLE_CFI_ICALL.
DISABLE_CFI_ICALL const Library* LoadSyncLibrary() {
  base::NativeLibraryLoadError error;
  base::NativeLibrary native =
      base::LoadNativeLibrary(SyncLibraryPath(), &error);
  if (!native) {
    LoadError() = error.ToString();
    LOG(WARNING) << "Firefox Sync is unavailable: " << LoadError();
    return nullptr;
  }
  auto* lib = new Library{
      reinterpret_cast<void (*)(HttpFn, const char*, bool)>(
          base::GetFunctionPointerFromNativeLibrary(native, "og_init")),
      reinterpret_cast<char* (*)(void*, const char*, const char*)>(
          base::GetFunctionPointerFromNativeLibrary(native, "og_call")),
      reinterpret_cast<void (*)(char*)>(
          base::GetFunctionPointerFromNativeLibrary(native, "og_free")),
  };
  if (!lib->init || !lib->call || !lib->free) {
    LoadError() = "bad Sync library";
    LOG(WARNING) << "Firefox Sync is unavailable: " << LoadError();
    return nullptr;
  }
  lib->init(&HttpCallback, DeviceName().c_str(), BUILDFLAG(IS_ANDROID));
  return lib;
}

// Once; call it on the sync sequence.
const Library* GetLibrary() {
  static const Library* library = LoadSyncLibrary();
  return library;
}


std::string ErrorJson(std::string_view message) {
  base::DictValue error;
  error.Set("error", message);
  return base::WriteJson(error).value_or("{}");
}

}  // namespace

// Sends the library's HTTP requests with the profile's network stack. The
// library calls Send() on the sync sequence, which waits for the UI thread.
// A call in flight when the service goes holds the last reference: the bridge,
// and the profile's URL loader factory with it, go on the UI thread.
class HttpBridge : public base::RefCountedThreadSafe<
                       HttpBridge,
                       content::BrowserThread::DeleteOnUIThread> {
 public:
  explicit HttpBridge(scoped_refptr<network::SharedURLLoaderFactory> factory)
      : factory_(std::move(factory)) {}

  std::string Send(std::string request) {
    base::WaitableEvent done;
    std::string response;
    content::GetUIThreadTaskRunner({})->PostTask(
        FROM_HERE,
        base::BindOnce(&HttpBridge::Start, this, std::move(request),
                       base::Unretained(&response), base::Unretained(&done)));
    // The sync sequence allows waiting; at shutdown it is abandoned.
    done.Wait();
    return response;
  }

 private:
  friend struct content::BrowserThread::DeleteOnThread<
      content::BrowserThread::UI>;
  friend class base::DeleteHelper<HttpBridge>;
  ~HttpBridge() = default;

  static void Finish(std::string* response,
                     base::WaitableEvent* done,
                     std::string json) {
    *response = std::move(json);
    done->Signal();
  }

  void Start(std::string request,
             std::string* response,
             base::WaitableEvent* done) {
    std::optional<base::DictValue> req = base::JSONReader::ReadDict(
        request, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
    const std::string* url = req ? req->FindString("url") : nullptr;
    const std::string* method = req ? req->FindString("method") : nullptr;
    if (!url || !method) {
      Finish(response, done, ErrorJson("bad request"));
      return;
    }
    auto resource = std::make_unique<network::ResourceRequest>();
    resource->url = GURL(*url);
    resource->method = *method;
    resource->credentials_mode = network::mojom::CredentialsMode::kOmit;
    std::string content_type = "application/json";
    if (const base::DictValue* headers = req->FindDict("headers")) {
      for (auto [name, value] : *headers) {
        if (!value.is_string()) {
          continue;
        }
        if (base::EqualsCaseInsensitiveASCII(name, "content-type")) {
          content_type = value.GetString();
        } else {
          resource->headers.SetHeader(name, value.GetString());
        }
      }
    }
    std::unique_ptr<network::SimpleURLLoader> loader =
        network::SimpleURLLoader::Create(std::move(resource),
                                         kTrafficAnnotation);
    if (const std::string* body = req->FindString("body")) {
      loader->AttachStringForUpload(*body, content_type);
    }
    loader->SetAllowHttpErrorResults(true);
    loader->SetTimeoutDuration(base::Minutes(1));
    network::SimpleURLLoader* raw = loader.get();
    // Like Chrome Sync's HttpBridge: sync responses have no fixed size bound.
    raw->DownloadToStringOfUnboundedSizeUntilCrashAndDie(
        factory_.get(),
        base::BindOnce(&HttpBridge::OnResponse, std::move(loader), response,
                       done));
  }

  static void OnResponse(std::unique_ptr<network::SimpleURLLoader> loader,
                         std::string* response,
                         base::WaitableEvent* done,
                         std::optional<std::string> body) {
    const network::mojom::URLResponseHead* head = loader->ResponseInfo();
    if (!head || !head->headers) {
      Finish(response, done, ErrorJson(net::ErrorToString(loader->NetError())));
      return;
    }
    base::DictValue result;
    result.Set("status", head->headers->response_code());
    base::DictValue headers;
    size_t iter = 0;
    std::string name, value;
    while (head->headers->EnumerateHeaderLines(&iter, &name, &value)) {
      headers.Set(base::ToLowerASCII(name), value);
    }
    result.Set("headers", std::move(headers));
    result.Set("body", body.value_or(""));
    Finish(response, done, base::WriteJson(result).value_or("{}"));
  }

  scoped_refptr<network::SharedURLLoaderFactory> factory_;
};

namespace {

DISABLE_CFI_ICALL void HttpCallback(void* ctx,
                                    const char* request_json,
                                    void* out,
                                    HttpSetFn set) {
  std::string response =
      ctx ? static_cast<HttpBridge*>(ctx)->Send(request_json)
          : ErrorJson("no network context");
  set(out, response.c_str());
}

// On the sync sequence.
DISABLE_CFI_ICALL base::DictValue CallLibrary(scoped_refptr<HttpBridge> http,
                            std::string method,
                            std::string args) {
  const Library* lib = GetLibrary();
  if (!lib) {
    base::DictValue error;
    error.Set("error", "the Sync library didn't load: " + LoadError());
    return error;
  }
  char* raw = lib->call(http.get(), method.c_str(), args.c_str());
  std::optional<base::DictValue> result = base::JSONReader::ReadDict(
      raw, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  lib->free(raw);
  if (!result) {
    result.emplace();
    result->Set("error", "bad result");
  }
  return std::move(*result);
}

}  // namespace

// Watches the sign-in tab for the redirect that carries the OAuth code.
class SigninWatcher : public content::WebContentsObserver {
 public:
  SigninWatcher(content::WebContents* contents,
                GURL redirect,
                FirefoxSyncService* service)
      : content::WebContentsObserver(contents),
        redirect_(std::move(redirect)),
        service_(service) {}

  void DidStartNavigation(content::NavigationHandle* handle) override {
    Check(handle->GetURL());
  }
  void DidRedirectNavigation(content::NavigationHandle* handle) override {
    Check(handle->GetURL());
  }
  // The user closed the sign-in tab: the sign-in is over.
  void WebContentsDestroyed() override { service_->CancelSignIn(); }

 private:
  void Check(const GURL& url) {
    GURL::Replacements clear;
    clear.ClearQuery();
    clear.ClearRef();
    if (url.ReplaceComponents(clear) != redirect_) {
      return;
    }
    std::string code, state;
    net::GetValueForKeyInQuery(url, "code", &code);
    net::GetValueForKeyInQuery(url, "state", &state);
    if (code.empty() || state.empty()) {
      return;
    }
    base::WeakPtr<content::WebContents> contents = web_contents()->GetWeakPtr();
    // Deletes this watcher soon, before the tab closes below.
    service_->CompleteSignIn(code, state);
    // Posted: closing a tab whose renderer is gone destroys it at once,
    // inside this navigation callback.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(
                       [](base::WeakPtr<content::WebContents> contents) {
                         if (contents) {
                           contents->ClosePage();
                         }
                       },
                       std::move(contents)));
  }

  GURL redirect_;
  raw_ptr<FirefoxSyncService> service_;
};

FirefoxSyncService::FirefoxSyncService(Profile* profile)
    : profile_(profile),
      sync_runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::WithBaseSyncPrimitives(),
           base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN})),
      http_(base::MakeRefCounted<HttpBridge>(
          profile->GetDefaultStoragePartition()
              ->GetURLLoaderFactoryForBrowserProcess())) {
  // Accounts signed in before the server setting were Mozilla's.
  PrefService* prefs = profile_->GetPrefs();
  if (!prefs->GetString(kSecretsPref).empty() &&
      !prefs->HasPrefPath(kServerPref)) {
    prefs->SetString(kServerPref, kMozillaServer);
  }
  // Before OnEncryptor, which may run right away.
  platform_ = CreatePlatform(profile_);
  synced_sessions_ = std::make_unique<RemoteTabs>(profile_);
  // Loads the library and proves it works.
  Call("version", {}, base::BindOnce([](base::DictValue result) {
         if (const std::string* version = result.FindString("ok")) {
           VLOG(1) << "Firefox Sync: " << *version;
         }
       }));
  g_browser_process->os_crypt_async()->GetInstance(base::BindOnce(
      &FirefoxSyncService::OnEncryptor, weak_factory_.GetWeakPtr()));
  history_saving_.Init(prefs);
  history_saving_.Add(
      prefs::kSavingBrowserHistoryDisabled,
      base::BindRepeating(&FirefoxSyncService::OnHistorySavingChanged,
                          base::Unretained(this)));
}

FirefoxSyncService::~FirefoxSyncService() = default;

// static
void FirefoxSyncService::RegisterProfilePrefs(
    user_prefs::PrefRegistrySyncable* registry) {
  registry->RegisterStringPref(kEmailPref, std::string());
  registry->RegisterStringPref(kNamePref, std::string());
  registry->RegisterStringPref(kAvatarUrlPref, std::string());
  registry->RegisterListPref(kRemoteTabsPref);
  registry->RegisterListPref(kDevicesPref);
  registry->RegisterIntegerPref(kReceiveIntervalPref, 15);
  registry->RegisterStringPref(kSecretsPref, std::string());
  registry->RegisterStringPref(kServerPref, std::string());
  registry->RegisterStringPref(kSyncServerPref, std::string());
  registry->RegisterTimePref(kLastSyncPref, base::Time());
  registry->RegisterListPref(kDisabledTypesPref);
  registry->RegisterTimePref(kHistorySincePref, base::Time());
  registry->RegisterListPref(kHistoryDeletionsPref);
}

void FirefoxSyncService::Shutdown() {
  // The SessionSyncService still exists: the factory depends on it.
  synced_sessions_->Clear();
  synced_sessions_.reset();
  platform_.reset();
  history_saving_.RemoveAll();
  adapters_.clear();
  signin_watcher_.reset();
  periodic_.Stop();
  receive_timer_.Stop();
  soon_.Stop();
  account_weak_factory_.InvalidateWeakPtrs();
  weak_factory_.InvalidateWeakPtrs();
}

void FirefoxSyncService::OnEncryptor(
    scoped_refptr<os_crypt_async::Encryptor> encryptor) {
  encryptor_ = std::move(encryptor);
  std::string saved;
  if (base::Base64Decode(profile_->GetPrefs()->GetString(kSecretsPref),
                         &saved) &&
      !saved.empty()) {
    std::string json;
    std::optional<base::DictValue> secrets;
    if (encryptor_->DecryptString(saved, &json)) {
      secrets = base::JSONReader::ReadDict(json,
                                           base::JSON_PARSE_CHROMIUM_EXTENSIONS);
    }
    if (secrets) {
      secrets_ = std::move(*secrets);
    } else {
      error_ = "Couldn't decrypt the saved account; sign in again.";
      needs_sign_in_ = true;
    }
  }
  CreateAdapters();
  if (signed_in()) {
    devices_ = profile_->GetPrefs()->GetList(kDevicesPref).Clone();
  }
  if (signed_in() && IsTypeEnabled("tabs")) {
    remote_tabs_ = profile_->GetPrefs()->GetList(kRemoteTabsPref).Clone();
    // Posted: this can run while the profile is created, before the browser
    // sets up the session serialization the tabs need.
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(
                       [](base::WeakPtr<FirefoxSyncService> service) {
                         if (service && service->synced_sessions_) {
                           service->synced_sessions_->Update(
                               service->remote_tabs_);
                         }
                       },
                       account_weak_factory_.GetWeakPtr()));
  }
  if (signed_in()) {
    platform_->OnSignedIn(true);
    SubscribePush();
  }
  periodic_.Start(FROM_HERE, kSyncInterval,
                  base::BindRepeating(&FirefoxSyncService::SyncNow,
                                      base::Unretained(this)));
  StartReceiveTimer();
  if (signed_in()) {
    ScheduleSync(kStartupDelay);
  }
  NotifyStatus();
}

void FirefoxSyncService::Call(const std::string& method,
                              base::DictValue args,
                              base::OnceCallback<void(base::DictValue)> reply) {
  args.Set("profile", profile_->GetPath().AsUTF8Unsafe());
  sync_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&CallLibrary, http_, method,
                     base::WriteJson(args).value_or("{}")),
      std::move(reply));
}

bool FirefoxSyncService::HasServer() const {
  return !profile_->GetPrefs()->GetString(kServerPref).empty() ||
         !base::Environment::Create()
              ->GetVar("OGANESSON_FXA_SERVER")
              .value_or("")
              .empty();
}

void FirefoxSyncService::SetServer(std::string_view input, bool sync_storage) {
  const char* pref = sync_storage ? kSyncServerPref : kServerPref;
  std::string text(base::TrimWhitespaceASCII(input, base::TRIM_ALL));
  std::string server;
  if (!text.empty()) {
    GURL url(text.find("://") == std::string::npos ? "https://" + text : text);
    if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() || !url.has_host()) {
      error_ = l10n_util::GetStringFUTF8(IDS_FIREFOX_SYNC_BAD_SERVER,
                                         base::UTF8ToUTF16(text));
      NotifyStatus();
      return;
    }
    // The sync server can live under a path; the accounts server is an
    // origin.
    server = sync_storage ? std::string(base::TrimString(url.spec(), "/",
                                                         base::TRIM_TRAILING))
                          : url::Origin::Create(url).Serialize();
  }
  if (server == profile_->GetPrefs()->GetString(pref)) {
    NotifyStatus();
    return;
  }
  // Keys and tokens belong to one server; this also drops a sign-in that's
  // under way.
  SignOut();
  profile_->GetPrefs()->SetString(pref, server);
  error_.clear();
  NotifyStatus();
}

void FirefoxSyncService::SignIn() {
  if (!HasServer()) {
    error_ = l10n_util::GetStringUTF8(IDS_FIREFOX_SYNC_NO_SERVER);
    NotifyStatus();
    return;
  }
  base::DictValue args;
  args.Set("server", profile_->GetPrefs()->GetString(kServerPref));
  args.Set("token_server", profile_->GetPrefs()->GetString(kSyncServerPref));
  Call("begin_signin", std::move(args),
       base::BindOnce(&FirefoxSyncService::OnBeginSignIn,
                      account_weak_factory_.GetWeakPtr()));
}

void FirefoxSyncService::OnBeginSignIn(base::DictValue result) {
  const base::DictValue* ok = result.FindDict("ok");
  const std::string* url = ok ? ok->FindString("url") : nullptr;
  const std::string* redirect = ok ? ok->FindString("redirect") : nullptr;
  if (!url || !redirect) {
    SetError(result);
    return;
  }
  content::WebContents* contents = platform_->OpenTab(GURL(*url));
  if (!contents) {
    error_ = l10n_util::GetStringUTF8(IDS_FIREFOX_SYNC_NO_WINDOW);
    NotifyStatus();
    return;
  }
  signin_watcher_ =
      std::make_unique<SigninWatcher>(contents, GURL(*redirect), this);
  // The last attempt's error, such as a server that isn't an accounts one.
  error_.clear();
  NotifyStatus();
}

void FirefoxSyncService::CompleteSignIn(const std::string& code,
                                        const std::string& state) {
  // Called from the watcher, which must not be deleted under itself.
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::move(signin_watcher_));
  base::DictValue args;
  args.Set("code", code);
  args.Set("state", state);
  Call("complete_signin", std::move(args),
       base::BindOnce(&FirefoxSyncService::OnCompleteSignIn,
                      account_weak_factory_.GetWeakPtr()));
}

void FirefoxSyncService::CancelSignIn() {
  if (!signin_watcher_) {
    return;
  }
  // Called from the watcher, which must not be deleted under itself.
  base::SequencedTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, std::move(signin_watcher_));
  NotifyStatus();
}

void FirefoxSyncService::OnCompleteSignIn(base::DictValue result) {
  const base::DictValue* ok = result.FindDict("ok");
  const std::string* account = ok ? ok->FindString("account") : nullptr;
  if (!account) {
    SetError(result);
    return;
  }
  // A sync or fetch still running is the last sign-in's: its reply would
  // bring back that account's state, and a sync can still be reading the
  // adapters replaced below.
  account_weak_factory_.InvalidateWeakPtrs();
  soon_.Stop();
  syncing_ = false;
  sync_again_ = false;
  polling_ = false;
  poll_again_ = false;
  pending_engines_ = base::DictValue();
  // A new sign-in starts a new sync state: the engine merges both sides.
  secrets_ = base::DictValue();
  secrets_.Set("account", *account);
  // After "Sync paused", another account keeps nothing of the last one's.
  const std::string old_email = profile_->GetPrefs()->GetString(kEmailPref);
  const base::DictValue* new_profile = ok->FindDict("profile");
  const std::string* new_email =
      new_profile ? new_profile->FindString("email") : nullptr;
  if (!old_email.empty() && new_email && *new_email != old_email) {
    devices_.clear();
    profile_->GetPrefs()->ClearPref(kDevicesPref);
    profile_->GetPrefs()->ClearPref(kHistorySincePref);
    profile_->GetPrefs()->ClearPref(kHistoryDeletionsPref);
    adapters_.erase("history");
    CreateAdapters();
    type_status_.clear();
    ClearRemoteTabs();
  }
  ApplyProfile(new_profile);
  error_.clear();
  needs_sign_in_ = false;
  SaveSecrets();
  platform_->OnSignedIn(true);
  SubscribePush();
  SyncNow();
}

void FirefoxSyncService::SignOut() {
  base::DictValue args;
  if (const std::string* account = secrets_.FindString("account")) {
    args.Set("account", *account);
  }
  Call("signout", std::move(args), base::DoNothing());
  // Replies to the signed-out account's sign-in and syncs, still running in
  // the library, would bring it back.
  account_weak_factory_.InvalidateWeakPtrs();
  signin_watcher_.reset();
  soon_.Stop();
  syncing_ = false;
  sync_again_ = false;
  polling_ = false;
  poll_again_ = false;
  last_poll_ = base::TimeTicks();
  retry_after_ = base::Time();
  pending_engines_ = base::DictValue();
  secrets_ = base::DictValue();
  profile_->GetPrefs()->ClearPref(kSecretsPref);
  profile_->GetPrefs()->ClearPref(kEmailPref);
  profile_->GetPrefs()->ClearPref(kNamePref);
  profile_->GetPrefs()->ClearPref(kAvatarUrlPref);
  devices_.clear();
  profile_->GetPrefs()->ClearPref(kDevicesPref);
  avatar_loader_.reset();
  platform_->ShowAccount(std::string(), std::string(), std::string(),
                         /*keep_picture=*/false);
  profile_->GetPrefs()->ClearPref(kLastSyncPref);
  profile_->GetPrefs()->ClearPref(kHistorySincePref);
  profile_->GetPrefs()->ClearPref(kHistoryDeletionsPref);
  // A new history adapter, without the deletions it holds.
  adapters_.erase("history");
  CreateAdapters();
  error_.clear();
  needs_sign_in_ = false;
  type_status_.clear();
  ClearRemoteTabs();
  platform_->OnSignedIn(false);
  NotifyStatus();
}

void FirefoxSyncService::ClearRemoteTabs() {
  remote_tabs_.clear();
  profile_->GetPrefs()->ClearPref(kRemoteTabsPref);
  synced_sessions_->Clear();
}

void FirefoxSyncService::ApplyProfile(const base::DictValue* account) {
  if (!account) {
    return;
  }
  PrefService* prefs = profile_->GetPrefs();
  const std::string* email = account->FindString("email");
  const std::string* name = account->FindString("name");
  const std::string* avatar = account->FindString("avatar");
  prefs->SetString(kEmailPref, email ? *email : "");
  prefs->SetString(kNamePref, name ? *name : "");
  std::string url = avatar ? *avatar : "";
  if (url == prefs->GetString(kAvatarUrlPref)) {
    // Only the name may have changed.
    platform_->ShowAccount(DisplayName(), std::string(), std::string(),
                           /*keep_picture=*/true);
    return;
  }
  prefs->SetString(kAvatarUrlPref, url);
  GURL avatar_url(url);
  if (!avatar_url.SchemeIsHTTPOrHTTPS()) {
    platform_->ShowAccount(DisplayName(), std::string(), std::string(),
                           /*keep_picture=*/false);
    return;
  }
  auto request = std::make_unique<network::ResourceRequest>();
  request->url = avatar_url;
  request->credentials_mode = network::mojom::CredentialsMode::kOmit;
  avatar_loader_ = network::SimpleURLLoader::Create(std::move(request),
                                                    kTrafficAnnotation);
  avatar_loader_->DownloadToString(
      profile_->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess()
          .get(),
      base::BindOnce(&FirefoxSyncService::OnAvatarDownloaded,
                     account_weak_factory_.GetWeakPtr(), url),
      kMaxAvatarSize);
}

std::string FirefoxSyncService::DisplayName() const {
  std::string name = profile_->GetPrefs()->GetString(kNamePref);
  return name.empty() ? profile_->GetPrefs()->GetString(kEmailPref) : name;
}

void FirefoxSyncService::OnAvatarDownloaded(
    const std::string& url,
    std::optional<std::string> body) {
  avatar_loader_.reset();
  if (!body) {
    // Tried again on the next sync.
    profile_->GetPrefs()->ClearPref(kAvatarUrlPref);
    return;
  }
  platform_->ShowAccount(DisplayName(), url, std::move(*body),
                         /*keep_picture=*/false);
}

bool FirefoxSyncService::HistoryBlocked() const {
  return profile_->GetPrefs()->GetBoolean(
      prefs::kSavingBrowserHistoryDisabled);
}

void FirefoxSyncService::OnHistorySavingChanged() {
  // A running sync's history adapter applies nothing (see OnSynced), and
  // OnSynced swaps the adapters. Before OnEncryptor there are none yet.
  if (encryptor_ && !syncing_) {
    CreateAdapters();
    if (!HistoryBlocked() && IsTypeEnabled("history")) {
      SyncNow();
    }
  }
  NotifyStatus();
}

bool FirefoxSyncService::IsTypeEnabled(const std::string& name) const {
  if (name == "history" && HistoryBlocked()) {
    return false;
  }
  const base::ListValue& disabled =
      profile_->GetPrefs()->GetList(kDisabledTypesPref);
  return !disabled.contains(name);
}

void FirefoxSyncService::SetTypeEnabled(const std::string& name,
                                        bool enabled) {
  // Adapters are only swapped between syncs.
  if (syncing_) {
    NotifyStatus();
    return;
  }
  {
    ScopedListPrefUpdate disabled(profile_->GetPrefs(), kDisabledTypesPref);
    disabled->EraseValue(base::Value(name));
    if (!enabled) {
      disabled->Append(name);
    }
  }
  CreateAdapters();
  if (name == "tabs" && !enabled) {
    ClearRemoteTabs();
  }
  if (enabled) {
    SyncNow();
  }
  NotifyStatus();
}

void FirefoxSyncService::CreateAdapters() {
  auto local_changed = base::BindRepeating(&FirefoxSyncService::OnLocalChange,
                                           base::Unretained(this));
  for (const DataType& type : kTypes) {
    if (!type.supported || !IsTypeEnabled(type.name)) {
      adapters_.erase(type.name);
      continue;
    }
    if (adapters_.contains(type.name)) {
      continue;
    }
    std::string name = type.name;
    if (name == "passwords") {
      auto store = ProfilePasswordStoreFactory::GetForProfile(
          profile_, ServiceAccessType::EXPLICIT_ACCESS);
      if (store) {
        adapters_[name] =
            std::make_unique<PasswordsAdapter>(std::move(store), local_changed);
      }
    } else if (name == "bookmarks") {
      adapters_[name] = std::make_unique<BookmarksAdapter>(
          BookmarkModelFactory::GetForBrowserContext(profile_), local_changed);
    } else if (name == "history") {
      if (auto* history = HistoryServiceFactory::GetForProfile(
              profile_, ServiceAccessType::EXPLICIT_ACCESS)) {
        adapters_[name] = std::make_unique<HistoryAdapter>(
            history, profile_->GetPrefs(),
            base::BindRepeating(&FirefoxSyncService::signed_in,
                                base::Unretained(this)),
            local_changed);
      }
    } else if (name == "tabs") {
      adapters_[name] = platform_->CreateTabsAdapter(local_changed);
    } else if (name == "addresses") {
      if (auto* pdm = autofill::PersonalDataManagerFactory::GetForBrowserContext(
              profile_)) {
        adapters_[name] = std::make_unique<AddressesAdapter>(
            &pdm->address_data_manager(), local_changed);
      }
    } else if (name == "creditcards") {
      if (auto* pdm = autofill::PersonalDataManagerFactory::GetForBrowserContext(
              profile_)) {
        adapters_[name] = std::make_unique<CreditCardsAdapter>(
            &pdm->payments_data_manager(), local_changed);
      }
    } else if (name == "extension-storage") {
      if (ContainersAdapter::Available(profile_->GetPrefs())) {
        adapters_[name] = std::make_unique<ContainersAdapter>(
            profile_->GetPrefs(), local_changed);
      }
    }
  }
}

void FirefoxSyncService::SyncNow() {
  if (!signed_in() || !encryptor_ || adapters_.empty()) {
    return;
  }
  if (syncing_) {
    sync_again_ = true;
    return;
  }
  // Every sync, Sync now included, waits for the servers' backoff.
  if (const base::TimeDelta wait = retry_after_ - base::Time::Now();
      wait.is_positive()) {
    ScheduleSync(wait);
    return;
  }
  syncing_ = true;
  NotifyStatus();
  // Collect every adapter's snapshot, then sync them together.
  pending_engines_ = base::DictValue();
  base::RepeatingClosure all_local = base::BarrierClosure(
      adapters_.size(), base::BindOnce(&FirefoxSyncService::OnAllLocal,
                                       account_weak_factory_.GetWeakPtr()));
  for (auto& [name, adapter] : adapters_) {
    adapter->GetLocal(base::BindOnce(&FirefoxSyncService::OnLocal,
                                     account_weak_factory_.GetWeakPtr(), name,
                                     all_local));
  }
}

void FirefoxSyncService::OnLocal(const std::string& name,
                                 base::RepeatingClosure done,
                                 base::Value local) {
  if (local.is_none()) {
    type_status_[name].error = "Couldn't read the local data.";
  } else if (local.is_string()) {
    type_status_[name].error = local.GetString();
  } else {
    const base::DictValue* engines = secrets_.FindDict("engines");
    const std::string* state = engines ? engines->FindString(name) : nullptr;
    base::DictValue engine;
    engine.Set("state", state ? *state : "");
    engine.Set("local", std::move(local));
    pending_engines_.Set(name, std::move(engine));
  }
  done.Run();
}

void FirefoxSyncService::OnAllLocal() {
  base::DictValue args;
  for (const char* field : {"account", "global"}) {
    if (const std::string* value = secrets_.FindString(field)) {
      args.Set(field, *value);
    }
  }
  args.Set("engines", std::move(pending_engines_));
  Call("sync", std::move(args),
       base::BindOnce(&FirefoxSyncService::OnSynced,
                      account_weak_factory_.GetWeakPtr()));
}

void FirefoxSyncService::OnSynced(base::DictValue result) {
  std::vector<SyncAdapter*> applied;
  const base::DictValue* reply = result.FindDict("ok");
  const std::optional<double> retry_after =
      (reply ? reply : &result)->FindDouble("retry_after");
  retry_after_ = retry_after
                     ? base::Time::FromMillisecondsSinceUnixEpoch(*retry_after)
                     : base::Time();
  if (base::DictValue* ok = result.FindDict("ok")) {
    for (const char* field : {"account", "global"}) {
      if (const std::string* value = ok->FindString(field)) {
        secrets_.Set(field, *value);
      }
    }
    base::DictValue* engine_states = secrets_.EnsureDict("engines");
    if (const base::DictValue* engines = ok->FindDict("engines")) {
      for (auto [name, value] : *engines) {
        const base::DictValue* engine = value.GetIfDict();
        TypeStatus& status = type_status_[name];
        const std::string* error =
            engine ? engine->FindString("error") : nullptr;
        if (!engine || error) {
          status.error = error ? *error
                               : l10n_util::GetStringUTF8(
                                     IDS_FIREFOX_SYNC_UNKNOWN_ERROR);
          LOG(WARNING) << "Firefox Sync: " << name << ": " << status.error;
          continue;
        }
        const std::string* warning = engine->FindString("warning");
        status.error = warning ? *warning : "";
        status.count =
            static_cast<int>(engine->FindDouble("count").value_or(0));
        auto adapter = adapters_.find(name);
        const base::ListValue* ops = engine->FindList("ops");
        if (name == "tabs" && ops) {
          remote_tabs_ = ops->Clone();
          profile_->GetPrefs()->SetList(kRemoteTabsPref, remote_tabs_.Clone());
          synced_sessions_->Update(remote_tabs_);
        }
        if (adapter != adapters_.end() && ops && IsTypeEnabled(name)) {
          adapter->second->Apply(*ops);
          applied.push_back(adapter->second.get());
        } else if (ops && name != "tabs") {
          // Turned off during the sync: the state stays, so the next sync
          // fetches these changes again.
          continue;
        }
        if (const std::string* state = engine->FindString("state")) {
          engine_states->Set(name, *state);
        }
      }
    }
    ApplyProfile(ok->FindDict("profile"));
    if (const base::ListValue* devices = ok->FindList("devices")) {
      devices_ = devices->Clone();
      profile_->GetPrefs()->SetList(kDevicesPref, devices_.Clone());
    }
    // The account saved below marks them handled.
    if (const base::ListValue* commands = ok->FindList("commands")) {
      ApplyCommands(*commands);
      last_poll_ = base::TimeTicks::Now();
    }
    error_.clear();
    needs_sign_in_ = false;
  } else {
    SetError(result);
  }
  base::RepeatingClosure stored = base::BarrierClosure(
      applied.size(),
      base::BindOnce(&FirefoxSyncService::OnSyncStored,
                     account_weak_factory_.GetWeakPtr(),
                     result.contains("ok")));
  for (SyncAdapter* adapter : applied) {
    adapter->WhenApplied(stored);
  }
}

void FirefoxSyncService::OnSyncStored(bool ok) {
  syncing_ = false;
  if (ok) {
    SaveSecrets();
    profile_->GetPrefs()->SetTime(kLastSyncPref, base::Time::Now());
  }
  // Drops the history adapter if saving history was turned off meanwhile.
  CreateAdapters();
  NotifyStatus();
  if (sync_again_) {
    sync_again_ = false;
    ScheduleSync(base::TimeDelta());
  }
  if (poll_again_) {
    poll_again_ = false;
    last_poll_ = base::TimeTicks();
    PollCommands();
  }
}

void FirefoxSyncService::ApplyCommands(const base::ListValue& commands) {
  for (const base::Value& value : commands) {
    const base::DictValue* command = value.GetIfDict();
    if (!command) {
      continue;
    }
    const std::string* type = command->FindString("type");
    const std::string* from = command->FindString("from");
    std::string sender = from ? *from : std::string();
    if (type && *type == "tab") {
      const std::string* url = command->FindString("url");
      const std::string* title = command->FindString("title");
      GURL gurl(url ? *url : std::string());
      // Another device on the account chose it, but only web pages open:
      // not javascript:, file: or the browser's own pages.
      if (gurl.SchemeIsHTTPOrHTTPS()) {
        platform_->OpenReceivedTab(sender, gurl, title ? *title : gurl.spec());
      }
    } else if (type && *type == "close") {
      std::vector<GURL> urls;
      if (const base::ListValue* list = command->FindList("urls")) {
        for (const base::Value& url : *list) {
          if (url.is_string()) {
            urls.emplace_back(url.GetString());
          }
        }
      }
      if (!urls.empty()) {
        platform_->CloseTabs(sender, urls);
      }
    }
  }
}

void FirefoxSyncService::PollCommands() {
  const std::string* account = secrets_.FindString("account");
  // A sync under way fetches them too.
  if (!account || !encryptor_ || polling_ || syncing_ ||
      (!last_poll_.is_null() &&
       base::TimeTicks::Now() - last_poll_ < kMinPollInterval)) {
    return;
  }
  polling_ = true;
  last_poll_ = base::TimeTicks::Now();
  base::DictValue args;
  args.Set("account", *account);
  Call("poll_commands", std::move(args),
       base::BindOnce(&FirefoxSyncService::OnPolled,
                      account_weak_factory_.GetWeakPtr()));
}

void FirefoxSyncService::OnPolled(base::DictValue result) {
  polling_ = false;
  if (poll_again_) {
    poll_again_ = false;
    last_poll_ = base::TimeTicks();
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(&FirefoxSyncService::PollCommands,
                                  account_weak_factory_.GetWeakPtr()));
  }
  const base::DictValue* ok = result.FindDict("ok");
  const std::string* account = ok ? ok->FindString("account") : nullptr;
  if (!account) {
    // The next sync shows the error, if it lasts.
    const std::string* error = result.FindString("error");
    LOG(WARNING) << "Firefox Sync: fetching sent tabs failed: "
                 << (error ? *error : "");
    return;
  }
  secrets_.Set("account", *account);
  // Saved first: the account marks the commands handled.
  SaveSecrets();
  if (const base::ListValue* commands = ok->FindList("commands")) {
    ApplyCommands(*commands);
  }
}

void FirefoxSyncService::SetPushEndpoint(const std::string& endpoint) {
  push_endpoint_ = endpoint;
  SubscribePush();
}

void FirefoxSyncService::SubscribePush() {
  const std::string* account = secrets_.FindString("account");
  if (push_endpoint_.empty() || !account || !encryptor_) {
    return;
  }
  base::DictValue args;
  args.Set("account", *account);
  args.Set("endpoint", push_endpoint_);
  Call("subscribe_push", std::move(args),
       base::BindOnce(&FirefoxSyncService::OnAccountChanged,
                      account_weak_factory_.GetWeakPtr()));
}

void FirefoxSyncService::OnPushReceived() {
  if (polling_ || syncing_) {
    poll_again_ = true;
    return;
  }
  last_poll_ = base::TimeTicks();
  PollCommands();
}

void FirefoxSyncService::SetReceiveInterval(int minutes) {
  if (std::ranges::contains(kReceiveIntervals, minutes)) {
    profile_->GetPrefs()->SetInteger(kReceiveIntervalPref, minutes);
    StartReceiveTimer();
  }
  NotifyStatus();
}

void FirefoxSyncService::StartReceiveTimer() {
  receive_timer_.Stop();
  const int minutes = profile_->GetPrefs()->GetInteger(kReceiveIntervalPref);
  if (minutes > 0) {
    receive_timer_.Start(FROM_HERE, base::Minutes(minutes),
                         base::BindRepeating(&FirefoxSyncService::PollCommands,
                                             base::Unretained(this)));
  }
}

void FirefoxSyncService::SendTab(const std::string& device_id,
                                 const GURL& url,
                                 const std::string& title) {
  const std::string* account = secrets_.FindString("account");
  if (!account || !url.SchemeIsHTTPOrHTTPS()) {
    return;
  }
  base::DictValue args;
  args.Set("account", *account);
  args.Set("device", device_id);
  args.Set("url", url.spec());
  args.Set("title", title);
  Call("send_tab", std::move(args),
       base::BindOnce(&FirefoxSyncService::OnAccountChanged,
                      account_weak_factory_.GetWeakPtr()));
}

void FirefoxSyncService::CloseRemoteTabs(const std::string& device_id,
                                         const std::vector<GURL>& urls) {
  const std::string* account = secrets_.FindString("account");
  if (!account || urls.empty()) {
    return;
  }
  base::ListValue list;
  for (const GURL& url : urls) {
    list.Append(url.spec());
  }
  base::DictValue args;
  args.Set("account", *account);
  args.Set("device", device_id);
  args.Set("urls", std::move(list));
  Call("close_tabs", std::move(args),
       base::BindOnce(&FirefoxSyncService::OnAccountChanged,
                      account_weak_factory_.GetWeakPtr()));
}

void FirefoxSyncService::OnAccountChanged(base::DictValue result) {
  const base::DictValue* ok = result.FindDict("ok");
  const std::string* account = ok ? ok->FindString("account") : nullptr;
  if (!account) {
    // Not the sync's error: the sync itself may be fine.
    const std::string* error = result.FindString("error");
    LOG(WARNING) << "Firefox Sync: " << (error ? *error : "");
    return;
  }
  secrets_.Set("account", *account);
  SaveSecrets();
}

void FirefoxSyncService::SaveSecrets() {
  std::string encrypted;
  if (!encryptor_ ||
      !encryptor_->EncryptString(base::WriteJson(secrets_).value_or("{}"),
                                 &encrypted)) {
    error_ = "Couldn't encrypt the account state.";
    return;
  }
  profile_->GetPrefs()->SetString(kSecretsPref,
                                  base::Base64Encode(encrypted));
}

void FirefoxSyncService::SetError(const base::DictValue& result) {
  const std::string* error = result.FindString("error");
  error_ = error ? *error
                 : l10n_util::GetStringUTF8(IDS_FIREFOX_SYNC_UNKNOWN_ERROR);
  needs_sign_in_ = result.FindBool("auth").value_or(false);
  LOG(WARNING) << "Firefox Sync: " << error_;
  NotifyStatus();
}

void FirefoxSyncService::ScheduleSync(base::TimeDelta delay) {
  soon_.Start(FROM_HERE, delay,
              base::BindOnce(&FirefoxSyncService::SyncNow,
                             base::Unretained(this)));
}

void FirefoxSyncService::OnLocalChange() {
  // Delayed, so changes in a row sync together; not restarted while it runs,
  // as busy tabs would put the sync off forever. A change during a sync, its
  // own applied changes too, syncs a while after it, not at once.
  if (!signed_in()) {
    return;
  }
  if (!soon_.IsRunning()) {
    ScheduleSync(kLocalChangeDelay);
  }
}

base::DictValue FirefoxSyncService::GetStatus() const {
  base::DictValue status;
  status.Set("signedIn", signed_in());
  status.Set("email", profile_->GetPrefs()->GetString(kEmailPref));
  status.Set("name", profile_->GetPrefs()->GetString(kNamePref));
  status.Set("syncing", syncing_);
  base::Time last = profile_->GetPrefs()->GetTime(kLastSyncPref);
  status.Set("lastSync", last.is_null() ? 0.0
                                        : last.InMillisecondsFSinceUnixEpoch());
  status.Set("error", error_);
  status.Set("needsSignIn", needs_sign_in_);
  status.Set("server", profile_->GetPrefs()->GetString(kServerPref));
  status.Set("syncServer", profile_->GetPrefs()->GetString(kSyncServerPref));
  status.Set("canSignIn", HasServer());
  status.Set("signingIn", !!signin_watcher_);
  status.Set("receiveInterval",
             profile_->GetPrefs()->GetInteger(kReceiveIntervalPref));
  base::ListValue types;
  for (const DataType& type : kTypes) {
    base::DictValue entry;
    entry.Set("name", type.name);
    entry.Set("label", l10n_util::GetStringUTF8(type.label_id));
    const bool supported =
        type.supported &&
        (type.name != std::string_view("extension-storage") ||
         ContainersAdapter::Available(profile_->GetPrefs()));
    entry.Set("supported", supported);
    entry.Set("enabled", supported && IsTypeEnabled(type.name));
    entry.Set("blocked", type.name == std::string_view("history") &&
                             HistoryBlocked());
    auto status_it = type_status_.find(type.name);
    if (status_it != type_status_.end()) {
      entry.Set("count", status_it->second.count);
      entry.Set("error", status_it->second.error);
    }
    types.Append(std::move(entry));
  }
  status.Set("types", std::move(types));
  status.Set("remoteTabs", remote_tabs_.Clone());
  return status;
}

base::CallbackListSubscription FirefoxSyncService::AddStatusObserver(
    base::RepeatingClosure callback) {
  return status_observers_.Add(std::move(callback));
}

void FirefoxSyncService::NotifyStatus() {
  status_observers_.Notify();
}

}  // namespace firefox_sync
