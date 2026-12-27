// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_running_script.h"

#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/task/bind_post_task.h"
#include "base/task/single_thread_task_runner.h"
#include "content/public/child/child_thread.h"
#include "extensions/common/mojom/context_type.mojom.h"
#include "extensions/common/mojom/firefox_running_script.mojom.h"
#include "extensions/renderer/script_context.h"
#include "extensions/renderer/script_context_set.h"
#include "mojo/public/cpp/bindings/binder_map.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

namespace {

using GetContentScriptCallback =
    mojom::FirefoxRunningScript::GetContentScriptCallback;

// The callback of one question. The interrupt and the task below share it, both
// on the main thread, and the first of them answers.
using Question = base::RefCountedData<GetContentScriptCallback>;

mojom::FirefoxContentScriptPtr GetContentScript(v8::Isolate* isolate) {
  if (!isolate->InContext()) {
    return nullptr;
  }
  v8::HandleScope handle_scope(isolate);
  const ScriptContext* const context =
      ScriptContextSet::GetContextByV8Context(isolate->GetCurrentContext());
  if (!context ||
      context->context_type() != mojom::ContextType::kContentScript ||
      !context->web_frame()) {
    return nullptr;
  }
  return mojom::FirefoxContentScript::New(
      context->host_id().id, context->web_frame()->GetLocalFrameToken());
}

// V8 calls this inside the script that runs, which then goes on.
void AnswerInScript(v8::Isolate* isolate, void* data) {
  const std::unique_ptr<scoped_refptr<Question>> question(
      static_cast<scoped_refptr<Question>*>(data));
  if ((*question)->data) {
    std::move((*question)->data).Run(GetContentScript(isolate));
  }
}

// The main thread reached its next task. A script that starts later, which the
// interrupt would find, isn't the one that kept the page busy.
void AnswerAfterTask(scoped_refptr<Question> question) {
  if (question->data) {
    std::move(question->data).Run(nullptr);
  }
}

// Lives on the IO thread.
class RunningScript : public mojom::FirefoxRunningScript {
 public:
  RunningScript(v8::Isolate* isolate,
                scoped_refptr<base::SingleThreadTaskRunner> main_thread)
      : isolate_(isolate), main_thread_(std::move(main_thread)) {}

  // mojom::FirefoxRunningScript:
  void GetContentScript(GetContentScriptCallback callback) override {
    auto question = base::MakeRefCounted<Question>(
        base::BindPostTaskToCurrentDefault(std::move(callback)));
    isolate_->RequestInterrupt(
        &AnswerInScript,
        std::make_unique<scoped_refptr<Question>>(question).release());
    main_thread_->PostTask(
        FROM_HERE, base::BindOnce(&AnswerAfterTask, std::move(question)));
  }

 private:
  // The main thread's, which lives as long as the process.
  const raw_ptr<v8::Isolate> isolate_;
  const scoped_refptr<base::SingleThreadTaskRunner> main_thread_;
};

void Bind(v8::Isolate* isolate,
          scoped_refptr<base::SingleThreadTaskRunner> main_thread,
          mojo::PendingReceiver<mojom::FirefoxRunningScript> receiver) {
  mojo::MakeSelfOwnedReceiver(
      std::make_unique<RunningScript>(isolate, std::move(main_thread)),
      std::move(receiver));
}

}  // namespace

void ExposeFirefoxRunningScript(mojo::BinderMap& binders) {
  binders.Add<mojom::FirefoxRunningScript>(
      base::BindRepeating(&Bind, base::Unretained(v8::Isolate::GetCurrent()),
                          base::SingleThreadTaskRunner::GetCurrentDefault()),
      content::ChildThread::Get()->GetIOTaskRunner());
}

}  // namespace extensions
