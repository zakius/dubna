// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_PLATFORM_LOADER_FETCH_FIREFOX_RESOURCE_TIMING_H_
#define THIRD_PARTY_BLINK_RENDERER_PLATFORM_LOADER_FETCH_FIREFOX_RESOURCE_TIMING_H_

#include "third_party/blink/public/mojom/timing/resource_timing.mojom-blink.h"
#include "third_party/blink/renderer/platform/platform_export.h"

namespace blink {

// Whether this process has run a Firefox add-on's script, which may ask for
// the details in ResourceTimingInfo::firefox_info.
bool KeepsFirefoxResourceTiming();

// What a PerformanceResourceTiming holds: the page's info, and for a Firefox
// add-on that may read the details (web_firefox_resource_timing.h), the one
// with them. Each read asks which script is running, since all worlds of the
// page share the entry.
class PLATFORM_EXPORT FirefoxResourceTiming {
 public:
  explicit FirefoxResourceTiming(mojom::blink::ResourceTimingInfoPtr info);
  ~FirefoxResourceTiming();

  mojom::blink::ResourceTimingInfo* operator->() const;

 private:
  mojom::blink::ResourceTimingInfoPtr info_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_PLATFORM_LOADER_FETCH_FIREFOX_RESOURCE_TIMING_H_
