// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_gecko_members.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include "base/strings/strcat.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/renderer/script_context.h"
#include "gin/converter.h"
#include "third_party/blink/public/web/web_firefox_gecko_members.h"
#include "ui/gfx/geometry/point_f.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-function-callback.h"
#include "v8/include/v8-function.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

namespace {

using CallInfo = v8::FunctionCallbackInfo<v8::Value>;

// KeyboardEvent.DOM_VK_*. Add-ons compare these with `keyCode`, so the keys
// that Gecko numbers in its own way (SEMICOLON, EQUALS, HYPHEN_MINUS, META and
// VOLUME_*) have the number that `keyCode` gives here.
constexpr std::pair<std::string_view, int32_t> kKeys[] = {
    {"CANCEL", 3},
    {"HELP", 6},
    {"BACK_SPACE", 8},
    {"TAB", 9},
    {"CLEAR", 12},
    {"RETURN", 13},
    {"SHIFT", 16},
    {"CONTROL", 17},
    {"ALT", 18},
    {"PAUSE", 19},
    {"CAPS_LOCK", 20},
    {"KANA", 21},
    {"HANGUL", 21},
    {"EISU", 22},
    {"JUNJA", 23},
    {"FINAL", 24},
    {"HANJA", 25},
    {"KANJI", 25},
    {"ESCAPE", 27},
    {"CONVERT", 28},
    {"NONCONVERT", 29},
    {"ACCEPT", 30},
    {"MODECHANGE", 31},
    {"SPACE", 32},
    {"PAGE_UP", 33},
    {"PAGE_DOWN", 34},
    {"END", 35},
    {"HOME", 36},
    {"LEFT", 37},
    {"UP", 38},
    {"RIGHT", 39},
    {"DOWN", 40},
    {"SELECT", 41},
    {"PRINT", 42},
    {"EXECUTE", 43},
    {"PRINTSCREEN", 44},
    {"INSERT", 45},
    {"DELETE", 46},
    {"0", 48},
    {"1", 49},
    {"2", 50},
    {"3", 51},
    {"4", 52},
    {"5", 53},
    {"6", 54},
    {"7", 55},
    {"8", 56},
    {"9", 57},
    {"COLON", 58},
    {"SEMICOLON", 186},
    {"LESS_THAN", 60},
    {"EQUALS", 187},
    {"GREATER_THAN", 62},
    {"QUESTION_MARK", 63},
    {"AT", 64},
    {"A", 65},
    {"B", 66},
    {"C", 67},
    {"D", 68},
    {"E", 69},
    {"F", 70},
    {"G", 71},
    {"H", 72},
    {"I", 73},
    {"J", 74},
    {"K", 75},
    {"L", 76},
    {"M", 77},
    {"N", 78},
    {"O", 79},
    {"P", 80},
    {"Q", 81},
    {"R", 82},
    {"S", 83},
    {"T", 84},
    {"U", 85},
    {"V", 86},
    {"W", 87},
    {"X", 88},
    {"Y", 89},
    {"Z", 90},
    {"WIN", 91},
    {"CONTEXT_MENU", 93},
    {"SLEEP", 95},
    {"NUMPAD0", 96},
    {"NUMPAD1", 97},
    {"NUMPAD2", 98},
    {"NUMPAD3", 99},
    {"NUMPAD4", 100},
    {"NUMPAD5", 101},
    {"NUMPAD6", 102},
    {"NUMPAD7", 103},
    {"NUMPAD8", 104},
    {"NUMPAD9", 105},
    {"MULTIPLY", 106},
    {"ADD", 107},
    {"SEPARATOR", 108},
    {"SUBTRACT", 109},
    {"DECIMAL", 110},
    {"DIVIDE", 111},
    {"F1", 112},
    {"F2", 113},
    {"F3", 114},
    {"F4", 115},
    {"F5", 116},
    {"F6", 117},
    {"F7", 118},
    {"F8", 119},
    {"F9", 120},
    {"F10", 121},
    {"F11", 122},
    {"F12", 123},
    {"F13", 124},
    {"F14", 125},
    {"F15", 126},
    {"F16", 127},
    {"F17", 128},
    {"F18", 129},
    {"F19", 130},
    {"F20", 131},
    {"F21", 132},
    {"F22", 133},
    {"F23", 134},
    {"F24", 135},
    {"NUM_LOCK", 144},
    {"SCROLL_LOCK", 145},
    {"WIN_OEM_FJ_JISHO", 146},
    {"WIN_OEM_FJ_MASSHOU", 147},
    {"WIN_OEM_FJ_TOUROKU", 148},
    {"WIN_OEM_FJ_LOYA", 149},
    {"WIN_OEM_FJ_ROYA", 150},
    {"CIRCUMFLEX", 160},
    {"EXCLAMATION", 161},
    {"DOUBLE_QUOTE", 162},
    {"HASH", 163},
    {"DOLLAR", 164},
    {"PERCENT", 165},
    {"AMPERSAND", 166},
    {"UNDERSCORE", 167},
    {"OPEN_PAREN", 168},
    {"CLOSE_PAREN", 169},
    {"ASTERISK", 170},
    {"PLUS", 171},
    {"PIPE", 172},
    {"HYPHEN_MINUS", 189},
    {"OPEN_CURLY_BRACKET", 174},
    {"CLOSE_CURLY_BRACKET", 175},
    {"TILDE", 176},
    {"VOLUME_MUTE", 173},
    {"VOLUME_DOWN", 174},
    {"VOLUME_UP", 175},
    {"COMMA", 188},
    {"PERIOD", 190},
    {"SLASH", 191},
    {"BACK_QUOTE", 192},
    {"OPEN_BRACKET", 219},
    {"BACK_SLASH", 220},
    {"CLOSE_BRACKET", 221},
    {"QUOTE", 222},
    {"META", 91},
    {"ALTGR", 225},
    {"WIN_ICO_HELP", 227},
    {"WIN_ICO_00", 228},
    {"PROCESSKEY", 229},
    {"WIN_ICO_CLEAR", 230},
    {"WIN_OEM_RESET", 233},
    {"WIN_OEM_JUMP", 234},
    {"WIN_OEM_PA1", 235},
    {"WIN_OEM_PA2", 236},
    {"WIN_OEM_PA3", 237},
    {"WIN_OEM_WSCTRL", 238},
    {"WIN_OEM_CUSEL", 239},
    {"WIN_OEM_ATTN", 240},
    {"WIN_OEM_FINISH", 241},
    {"WIN_OEM_COPY", 242},
    {"WIN_OEM_AUTO", 243},
    {"WIN_OEM_ENLW", 244},
    {"WIN_OEM_BACKTAB", 245},
    {"ATTN", 246},
    {"CRSEL", 247},
    {"EXSEL", 248},
    {"EREOF", 249},
    {"PLAY", 250},
    {"ZOOM", 251},
    {"PA1", 253},
    {"WIN_OEM_CLEAR", 254},
};

void ThrowIllegalInvocation(v8::Isolate* isolate) {
  isolate->ThrowException(v8::Exception::TypeError(
      gin::StringToV8(isolate, "Illegal invocation")));
}

template <bool kTop>
void GetElementScrollMax(const CallInfo& info) {
  const std::optional<gfx::PointF> max = blink::FirefoxScrollMax(info.This());
  if (!max) {
    ThrowIllegalInvocation(info.GetIsolate());
    return;
  }
  info.GetReturnValue().Set(static_cast<double>(kTop ? max->y() : max->x()));
}

// A window's getter belongs to that window, also when the script of another
// frame calls it.
template <bool kY>
void GetWindowScrollMax(const CallInfo& info) {
  const gfx::PointF max =
      blink::FirefoxWindowScrollMax(info.GetIsolate()->GetCurrentContext());
  info.GetReturnValue().Set(
      static_cast<int32_t>(std::round(kY ? max.y() : max.x())));
}

template <bool kY>
void GetInnerScreen(const CallInfo& info) {
  const gfx::PointF origin =
      blink::FirefoxInnerScreen(info.GetIsolate()->GetCurrentContext());
  info.GetReturnValue().Set(static_cast<double>(kY ? origin.y() : origin.x()));
}

void GetOriginalTarget(const CallInfo& info) {
  v8::Isolate* isolate = info.GetIsolate();
  v8::Local<v8::Value> target =
      blink::FirefoxOriginalTarget(isolate->GetCurrentContext(), info.This());
  if (target.IsEmpty()) {
    ThrowIllegalInvocation(isolate);
    return;
  }
  info.GetReturnValue().Set(target);
}

// Gecko's differs from `target` only when a click lands on a text node.
void GetExplicitOriginalTarget(const CallInfo& info) {
  v8::Isolate* isolate = info.GetIsolate();
  v8::Local<v8::Value> target;
  if (info.This()
          ->Get(isolate->GetCurrentContext(),
                gin::StringToSymbol(isolate, "target"))
          .ToLocal(&target)) {
    info.GetReturnValue().Set(target);
  }
}

// The object `name` of `holder`, such as the interface Event of a window, or an
// empty handle.
v8::Local<v8::Object> GetObject(v8::Local<v8::Context> context,
                                v8::Local<v8::Object> holder,
                                std::string_view name) {
  v8::Local<v8::Value> value;
  return !holder.IsEmpty() &&
                 holder
                     ->Get(context,
                           gin::StringToSymbol(v8::Isolate::GetCurrent(), name))
                     .ToLocal(&value) &&
                 value->IsObject()
             ? value.As<v8::Object>()
             : v8::Local<v8::Object>();
}

void AddGetter(v8::Local<v8::Context> context,
               v8::Local<v8::Object> object,
               std::string_view name,
               v8::FunctionCallback callback) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Function> getter;
  if (object.IsEmpty() ||
      !v8::Function::New(context, callback, v8::Local<v8::Value>(), 0,
                         v8::ConstructorBehavior::kThrow,
                         v8::SideEffectType::kHasNoSideEffect)
           .ToLocal(&getter)) {
    return;
  }
  getter->SetName(
      gin::StringToSymbol(isolate, base::StrCat({"get ", name})));
  object->SetAccessorProperty(gin::StringToSymbol(isolate, name), getter);
}

// As Gecko's [Replaceable]: a script's own `var scrollMaxY` takes its place.
void AddReplaceableGetter(v8::Local<v8::Context> context,
                          std::string_view name,
                          v8::FunctionCallback callback) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  v8::Local<v8::Name> key = gin::StringToSymbol(isolate, name);
  auto replace = [](const CallInfo& info) {
    std::ignore = info.This()->CreateDataProperty(
        info.GetIsolate()->GetCurrentContext(), info.DataV2().As<v8::Name>(),
        info[0]);
  };
  v8::Local<v8::Function> getter;
  v8::Local<v8::Function> setter;
  if (v8::Function::New(context, callback, v8::Local<v8::Value>(), 0,
                        v8::ConstructorBehavior::kThrow,
                        v8::SideEffectType::kHasNoSideEffect)
          .ToLocal(&getter) &&
      v8::Function::New(context, replace, key, 1,
                        v8::ConstructorBehavior::kThrow)
          .ToLocal(&setter)) {
    context->Global()->SetAccessorProperty(key, getter, setter);
  }
}

}  // namespace

void AddFirefoxGeckoMembers(ScriptContext* script_context) {
  const Extension* extension = script_context->extension();
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return;
  }
  v8::Isolate* isolate = script_context->isolate();
  v8::Local<v8::Context> context = script_context->v8_context();
  v8::Context::Scope context_scope(context);
  v8::MicrotasksScope microtasks_scope(
      context, v8::MicrotasksScope::kDoNotRunMicrotasks);

  // No script has run in `context` yet.
  v8::Local<v8::Object> global = context->Global();
  v8::Local<v8::Object> element =
      GetObject(context, GetObject(context, global, "Element"), "prototype");
  AddGetter(context, element, "scrollTopMax", &GetElementScrollMax<true>);
  AddGetter(context, element, "scrollLeftMax", &GetElementScrollMax<false>);
  AddReplaceableGetter(context, "scrollMaxX", &GetWindowScrollMax<false>);
  AddReplaceableGetter(context, "scrollMaxY", &GetWindowScrollMax<true>);
  AddGetter(context, global, "mozInnerScreenX", &GetInnerScreen<false>);
  AddGetter(context, global, "mozInnerScreenY", &GetInnerScreen<true>);
  v8::Local<v8::Object> event =
      GetObject(context, GetObject(context, global, "Event"), "prototype");
  AddGetter(context, event, "originalTarget", &GetOriginalTarget);
  AddGetter(context, event, "explicitOriginalTarget",
            &GetExplicitOriginalTarget);

  v8::Local<v8::Object> keyboard_event =
      GetObject(context, global, "KeyboardEvent");
  v8::Local<v8::Object> keyboard_event_prototype =
      GetObject(context, keyboard_event, "prototype");
  if (keyboard_event_prototype.IsEmpty()) {
    return;
  }
  for (const auto& [name, value] : kKeys) {
    v8::Local<v8::Name> key =
        gin::StringToSymbol(isolate, base::StrCat({"DOM_VK_", name}));
    for (v8::Local<v8::Object> object :
         {keyboard_event, keyboard_event_prototype}) {
      std::ignore = object->DefineOwnProperty(
          context, key, v8::Integer::New(isolate, value),
          static_cast<v8::PropertyAttribute>(v8::ReadOnly | v8::DontDelete));
    }
  }
}

}  // namespace extensions
