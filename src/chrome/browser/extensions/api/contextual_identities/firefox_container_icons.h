// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_CONTEXTUAL_IDENTITIES_FIREFOX_CONTAINER_ICONS_H_
#define CHROME_BROWSER_EXTENSIONS_API_CONTEXTUAL_IDENTITIES_FIREFOX_CONTAINER_ICONS_H_

#include <map>
#include <string>

#include "mojo/public/cpp/bindings/pending_remote.h"
#include "services/network/public/mojom/url_loader_factory.mojom.h"

namespace extensions {

class Extension;

// Firefox's URL of a container icon is this, the icon's name and ".svg".
inline constexpr char kFirefoxContainerIconUrlPrefix[] =
    "resource://usercontext-content/";

// Firefox add-ons (dubna's webextensions/README.md): Firefox's container
// icons at Firefox's URLs, which contextualIdentities gives as iconUrl, for
// the pages and workers of `extension` if it is a Firefox add-on. `factories`
// are ContentBrowserClient's non-network URL loader factories, by scheme.
void AddFirefoxContainerIcons(
    const Extension& extension,
    std::map<std::string,
             mojo::PendingRemote<network::mojom::URLLoaderFactory>>&
        factories);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_CONTEXTUAL_IDENTITIES_FIREFOX_CONTAINER_ICONS_H_
