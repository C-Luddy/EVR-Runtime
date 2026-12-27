// menu/settings_page.h: the page "EVR-Runtime" of the game's settings menu on PC (evr_settings.h has its rows and its file,
// plugins\evr-settings.json). One option so far: "Disable CDN Maps". On, the maps the CDN brought (the Christmas lobby) are
// not loaded, from the next lobby on; they stay on disk. EchoCombat, posters, cosmetics and the player's own maps are never
// touched. A new map on the CDN turns it off again (evr::settings::MapsListed).
#pragma once

#include <string>
#include <vector>

namespace evr_settings_page {

/// Reads what the player picked. Clients only, before the maps and the CDN's worker start.
void Prepare();

/// The page itself. `maps`: this start loads CDN maps at all (config.json); without it there is nothing to show.
void Install(bool maps);

/// The CDN's maps are not to be loaded now. Any thread.
bool MapsOff();

/// The worker read the CDN: the names of all its maps.
void MapsListed(const std::vector<std::string>& names);

}  // namespace evr_settings_page
