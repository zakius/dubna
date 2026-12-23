// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_API_FIREFOX_FRAME_IDS_H_
#define EXTENSIONS_RENDERER_API_FIREFOX_FRAME_IDS_H_

#include "extensions/renderer/bindings/api_binding_hooks.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

class APISignature;
class APITypeReferenceMap;
class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): runtime.getDocumentId and
// runtime.getFrameId, which RuntimeHooksDelegate hands here. They return the
// documentId and the frameId that webNavigation, webRequest and scripting give
// for the frame of a window, local or remote, or of an <iframe>, <frame>,
// <embed> or <object> element, synchronously, as in Firefox. The IDs are the
// browser's, so the renderer asks for them with a synchronous message
// (extensions/browser/firefox_frame_ids.h). The documentId has Firefox's form
// (firefox_document_ids.h). Other targets throw Firefox's error. For a frame
// that is gone, getDocumentId throws and getFrameId returns -1.
APIBindingHooks::RequestResult HandleFirefoxGetDocumentId(
    ScriptContext* script_context,
    const APISignature* signature,
    const v8::LocalVector<v8::Value>& arguments,
    const APITypeReferenceMap& refs);
APIBindingHooks::RequestResult HandleFirefoxGetFrameId(
    ScriptContext* script_context,
    const APISignature* signature,
    const v8::LocalVector<v8::Value>& arguments,
    const APITypeReferenceMap& refs);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_API_FIREFOX_FRAME_IDS_H_
