// Local EncoDeck / Atrium earbuds cache discovery (manifest.json, PNGs, and loop animations).
#pragma once

#include "icon_image.h"

#include <string>

namespace atrium::earbuds {

struct EarbudsAssets {
    std::wstring detailPng;
    std::wstring casePng;
    std::wstring leftBudPng;
    std::wstring rightBudPng;
    std::wstring videoLightMp4;
    std::wstring videoDarkMp4;

    bool HasImages() const { return !leftBudPng.empty() || !rightBudPng.empty() || !casePng.empty() || !detailPng.empty(); }
    bool HasVideo() const { return !videoLightMp4.empty() || !videoDarkMp4.empty(); }
};

// Parses an EncoDeck-compatible manifest.json and resolves existing relative asset paths under baseDir.
EarbudsAssets ParseEarbudsManifestJson(const std::wstring& utf16Json, const std::wstring& baseDir);

// Looks up cached assets in %LOCALAPPDATA%\Atrium\earbuds and %LOCALAPPDATA%\EncoDeck\Resources\downloads.
EarbudsAssets FindLocalEarbudsAssets(const std::wstring& productId = L"067C10");

// Decodes a local PNG into premultiplied BGRA via WIC (empty on missing/invalid file).
IconImage LoadPngImageWic(const std::wstring& path);

} // namespace atrium::earbuds
