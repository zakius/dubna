// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/messaging/firefox_native_host_launcher.h"

#include <optional>
#include <string>
#include <utility>

#include "base/check.h"
#include "base/command_line.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/files/platform_file.h"
#include "base/functional/bind.h"
#include "base/json/json_reader.h"
#include "base/location.h"
#include "base/logging.h"
#include "base/memory/ptr_util.h"
#include "base/process/process.h"
#include "base/task/task_runner.h"
#include "base/task/thread_pool.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/extensions/api/messaging/launch_context.h"
#include "chrome/browser/extensions/api/messaging/native_messaging_logging.h"
#include "chrome/browser/extensions/api/messaging/native_process_launcher.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/firefox_native_manifests.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_native_application.h"
#include "net/base/file_stream.h"
#include "url/gurl.h"

#if !BUILDFLAG(IS_WIN)
#include <unistd.h>
#endif

namespace extensions {

namespace {

// An application registered for Firefox.
struct FirefoxHost {
  base::FilePath manifest;
  base::FilePath program;
};

// The application `name` in the manifest at `path`, when that is a valid one
// that allows the add-on `gecko_id`.
std::optional<FirefoxHost> ReadManifest(const base::FilePath& path,
                                        const std::string& name,
                                        const std::string& gecko_id) {
  std::string json;
  if (!base::ReadFileToString(path, &json)) {
    return std::nullopt;
  }
  const std::optional<base::DictValue> manifest =
      base::JSONReader::ReadDict(json, base::JSON_PARSE_RFC);
  if (!manifest) {
    NM_LOG(WARNING) << path << " isn't valid JSON.";
    return std::nullopt;
  }
  // Firefox's schema requires each of these (native_manifest.json).
  const std::string* manifest_name = manifest->FindString("name");
  const std::string* description = manifest->FindString("description");
  const std::string* type = manifest->FindString("type");
  const std::string* program_path = manifest->FindString("path");
  const base::ListValue* allowed = manifest->FindList("allowed_extensions");
  if (!manifest_name || *manifest_name != name || !description || !type ||
      *type != "stdio" || !program_path || !allowed) {
    NM_LOG(WARNING) << path << " isn't the manifest of a native application "
                    << name << " for Firefox.";
    return std::nullopt;
  }
  if (!allowed->contains(gecko_id)) {
    NM_LOG(WARNING) << path << " doesn't allow the add-on " << gecko_id;
    return std::nullopt;
  }

  base::FilePath program = base::FilePath::FromUTF8Unsafe(*program_path);
#if BUILDFLAG(IS_WIN)
  program = program.NormalizePathSeparators();
  if (!program.IsAbsolute()) {
    program = path.DirName().Append(program);
  }
#else
  if (!program.IsAbsolute()) {
    NM_LOG(WARNING) << path << " has a relative path.";
    return std::nullopt;
  }
#endif
  return FirefoxHost{.manifest = path, .program = program};
}

std::optional<FirefoxHost> FindHost(const std::string& name,
                                    const std::string& gecko_id,
                                    bool allow_user_level_hosts) {
  // The name becomes part of a path, and comes from a renderer.
  if (!IsFirefoxNativeApplicationName(name)) {
    return std::nullopt;
  }
  for (const base::FilePath& path :
       FirefoxNativeManifestPaths(FirefoxNativeManifest::kNativeApplication,
                                  name, allow_user_level_hosts)) {
    if (std::optional<FirefoxHost> host = ReadManifest(path, name, gecko_id)) {
      return host;
    }
  }
  return std::nullopt;
}

// Without this check, a missing program would seem to start and exit: on Linux
// it is the new process that fails to run it.
bool IsProgram(const base::FilePath& path) {
#if BUILDFLAG(IS_WIN)
  return base::PathExists(path) && !base::DirectoryExists(path);
#else
  return access(path.value().c_str(), X_OK) == 0 &&
         !base::DirectoryExists(path);
#endif
}

class FirefoxNativeHostLauncher : public NativeProcessLauncher {
 public:
  FirefoxNativeHostLauncher(
      const std::string& gecko_id,
      bool allow_user_level_hosts,
      std::unique_ptr<NativeProcessLauncher> chromium_launcher)
      : gecko_id_(gecko_id),
        allow_user_level_hosts_(allow_user_level_hosts),
        chromium_launcher_(std::move(chromium_launcher)) {}

  // NativeProcessLauncher:
  void Launch(const GURL& origin,
              const std::string& native_host_name,
              LaunchedCallback callback) const override {
    CHECK(!context_);
    // `Unretained` is safe: the context never runs its callback once it is
    // gone, and this owns it.
    context_ = LaunchContext::StartFirefoxHost(
        gecko_id_, allow_user_level_hosts_, native_host_name,
        base::BindOnce(&FirefoxNativeHostLauncher::OnComplete,
                       base::Unretained(this), origin, native_host_name,
                       std::move(callback)));
  }

 private:
  void OnComplete(const GURL& origin,
                  const std::string& native_host_name,
                  LaunchedCallback callback,
                  LaunchResult result,
                  base::Process process,
                  base::PlatformFile read_file,
                  std::unique_ptr<net::FileStream> read_stream,
                  std::unique_ptr<net::FileStream> write_stream) const {
    context_.reset();
    if (result == RESULT_NOT_FOUND) {
      chromium_launcher_->Launch(origin, native_host_name, std::move(callback));
      return;
    }
    std::move(callback).Run(result, std::move(process), read_file,
                            std::move(read_stream), std::move(write_stream));
  }

  const std::string gecko_id_;
  const bool allow_user_level_hosts_;
  const std::unique_ptr<NativeProcessLauncher> chromium_launcher_;

  // A launch in progress.
  mutable std::unique_ptr<LaunchContext> context_;
};

}  // namespace

// static
std::unique_ptr<LaunchContext> LaunchContext::StartFirefoxHost(
    const std::string& gecko_id,
    bool allow_user_level_hosts,
    const std::string& native_host_name,
    NativeProcessLauncher::LaunchedCallback callback) {
  // As NativeProcessLauncher's own.
  scoped_refptr<base::TaskRunner> task_runner =
      base::ThreadPool::CreateTaskRunner(
          {base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::CONTINUE_ON_SHUTDOWN, base::MayBlock()});
  auto instance =
      base::WrapUnique(new LaunchContext(task_runner, std::move(callback)));
  task_runner->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(
          [](const std::string& add_on, bool allow_user_level,
             const std::string& name) {
            const std::optional<FirefoxHost> host =
                FindHost(name, add_on, allow_user_level);
            if (!host) {
              return BackgroundLaunchResult(
                  NativeProcessLauncher::RESULT_NOT_FOUND);
            }
            if (IsProgram(host->program)) {
              base::CommandLine command_line(host->program);
              command_line.AppendArgPath(host->manifest);
              command_line.AppendArg(add_on);
              // On Windows, Firefox starts an .exe without cmd.exe.
              if (auto state = LaunchNativeProcess(
                      command_line,
                      /*native_hosts_executables_launch_directly=*/true)) {
                return BackgroundLaunchResult(*std::move(state));
              }
            }
            return BackgroundLaunchResult(
                NativeProcessLauncher::RESULT_FAILED_TO_START);
          },
          gecko_id, allow_user_level_hosts, native_host_name),
      base::BindOnce(&OnProcessLaunched, instance->GetWeakPtr()));
  return instance;
}

std::unique_ptr<NativeProcessLauncher> WithFirefoxNativeHosts(
    content::BrowserContext* context,
    const ExtensionId& id,
    bool allow_user_level_hosts,
    std::unique_ptr<NativeProcessLauncher> chromium_launcher) {
  const Extension* extension =
      ExtensionRegistry::Get(context)->enabled_extensions().GetByID(id);
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return chromium_launcher;
  }
  const std::string gecko_id = OwnGeckoId(*extension);
  if (gecko_id.empty()) {
    return chromium_launcher;
  }
  return std::make_unique<FirefoxNativeHostLauncher>(
      gecko_id, allow_user_level_hosts, std::move(chromium_launcher));
}

}  // namespace extensions
