// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_MEMBRANE_H_
#define EXTENSIONS_RENDERER_FIREFOX_MEMBRANE_H_

#include <string>
#include <string_view>

#include "base/functional/function_ref.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-local-handle.h"

namespace extensions::firefox_membrane {

// Firefox add-ons (dubna's webextensions/README.md): views, what one world of a
// document gets for an object of another world. Firefox has wrappers between
// its compartments for that.
//
// An object of one world must never reach the other as it is: a script could
// take the other world's Function from its constructor and run code there. A
// view is a Proxy of the viewer whose traps act on the original in the viewed
// world. What a value becomes on its way through a view is up to the Rules:
// - firefox_user_script_membrane.cc: an api_script looks at its user script;
// - firefox_page_objects.cc: a content script looks at the page.

using CallInfo = v8::FunctionCallbackInfo<v8::Value>;

struct Worlds;

struct Rules {
  // What the viewer gets for the viewed world's `value`.
  v8::Local<v8::Value> (*to_viewer)(const Worlds& worlds,
                                    v8::Local<v8::Value> value);
  // The same for what the viewed world threw.
  v8::Local<v8::Value> (*error_to_viewer)(const Worlds& worlds,
                                          v8::Local<v8::Value> error);
  // The viewed world's value that the viewer's `value` stands for, or an empty
  // handle if the viewed world may not have `value`.
  v8::MaybeLocal<v8::Value> (*to_viewed)(const Worlds& worlds,
                                         v8::Local<v8::Value> value);
  // Whether the views are of a page's objects. Blink takes such a view of a DOM
  // object as that object, and the views of a document that is gone are dead.
  bool is_page = false;
  // The rules of the view that Firefox's `wrappedJSObject` is, or null if the
  // view itself is that already.
  const Rules* waived = nullptr;
  // The private key under which an original has the Links to its views, one for
  // each viewer: frames of one origin share their objects.
  std::string view_key;
  // The private key under which the viewer's global has the views' traps.
  std::string traps_key;
};

// The two contexts that a view is between. Functions find them again by
// `anchor`, an object of the viewed context that no script ever gets.
//
// The contexts always come from here, never from a value's own creation
// context: a window of another origin has one too, in which its origin's
// checks would pass.
struct Worlds {
  v8::Local<v8::Context> viewer;
  v8::Local<v8::Context> viewed;
  v8::Local<v8::Object> anchor;
  const Rules* rules = nullptr;
};

// An object of one world, as the other world's functions and objects keep it.
struct Link {
  v8::Local<v8::Object> original;
  Worlds worlds;
  // An object of the document that the original is from, or empty if nothing is
  // known of it.
  v8::Local<v8::Object> home;
};

// The same two worlds with the rules of `wrappedJSObject`.
Worlds Waive(const Worlds& worlds);

// The private key of the Link that a view, its Proxy's target and a copy have
// to their original. No script sees a private key, and no Proxy trap or
// interceptor runs for one.
inline constexpr char kLinkKey[] = "dubnaMembraneLink";

// Whether the viewer's script still runs, which it doesn't once its document is
// gone.
bool IsAlive(v8::Local<v8::Context> viewer);

// `rules` has to live as long as the renderer.
Worlds Connect(v8::Local<v8::Context> viewer,
               v8::Local<v8::Context> viewed,
               const Rules& rules);

v8::Local<v8::Value> LinkValue(
    const Worlds& worlds,
    v8::Local<v8::Value> original,
    v8::Local<v8::Object> home = v8::Local<v8::Object>());
Link ReadLink(v8::Local<v8::Value> value);

// The private `key` of `object`, an object of `context`'s world, or an empty
// handle. V8 checks no access for a private key, so this is no proof that the
// world may use `object`.
v8::Local<v8::Object> GetPrivateObject(v8::Local<v8::Context> context,
                                       v8::Local<v8::Object> object,
                                       std::string_view key);
void SetPrivateObject(v8::Local<v8::Context> context,
                      v8::Local<v8::Object> object,
                      std::string_view key,
                      v8::Local<v8::Value> value);

// An object's private `key` with a value for each pair of worlds that came upon
// it, as two frames' scripts do with the same object. GetPaired() returns the
// value for `worlds`, or an empty handle.
v8::Local<v8::Object> GetPaired(const Worlds& worlds,
                                v8::Local<v8::Context> context,
                                v8::Local<v8::Object> object,
                                std::string_view key);
void AddPaired(const Worlds& worlds,
               v8::Local<v8::Context> context,
               v8::Local<v8::Object> object,
               std::string_view key,
               v8::Local<v8::Object> value);

// Runs `operation` in `context`. If it throws, returns false with what it threw
// in `error`, which stays empty when the script is being stopped.
bool Try(v8::Local<v8::Context> context,
         v8::Local<v8::Value>* error,
         base::FunctionRef<bool()> operation);

v8::Local<v8::Function> NewFunction(
    v8::Local<v8::Context> context,
    v8::FunctionCallback callback,
    v8::Local<v8::Value> data,
    v8::ConstructorBehavior behavior = v8::ConstructorBehavior::kThrow);

void ThrowError(v8::Local<v8::Context> context, std::string_view message);

// Firefox's TypeError for what is left of a document that is gone.
v8::Local<v8::Value> NewDeadObjectError(v8::Local<v8::Context> context);
void ThrowDeadObjectError(v8::Local<v8::Context> context);

// Array.isArray(), which looks through Proxies.
bool IsArray(v8::Local<v8::Value> value);

// The class of `value`, an object of `context`'s world, as Firefox's
// getClassName() names it.
std::string ClassName(v8::Local<v8::Context> context,
                      v8::Local<v8::Object> value);

// The names of the enumerable properties of `object` itself.
v8::LocalVector<v8::Name> PropertyNames(v8::Local<v8::Context> context,
                                        v8::Local<v8::Object> object);

// An empty array as long as `source`, which may be sparse.
v8::Local<v8::Object> NewArrayLike(v8::Local<v8::Context> context,
                                   v8::Local<v8::Array> source);

// Puts `text` and the viewer's `error` in the document's console.
void ReportError(const Worlds& worlds,
                 std::string_view text,
                 v8::Local<v8::Value> error);

// The view that `original` has already, or an empty handle.
v8::Local<v8::Object> KnownView(const Worlds& worlds,
                                v8::Local<v8::Object> original);

// The viewer's view of the viewed world's `original`: always the same one, so
// that a script can compare them.
v8::Local<v8::Object> View(const Worlds& worlds,
                           v8::Local<v8::Object> original);

}  // namespace extensions::firefox_membrane

#endif  // EXTENSIONS_RENDERER_FIREFOX_MEMBRANE_H_
