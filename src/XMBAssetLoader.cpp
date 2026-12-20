#include "XMBAssetLoader.hpp"

#include <Geode/utils/file.hpp>
#include <Geode/cocos/label_nodes/CCLabelBMFont.h>
#include <Geode/cocos/platform/CCFileUtils.h>
#include <Geode/cocos/platform/CCImage.h>
#include <Geode/cocos/textures/CCTexture2D.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <iomanip>
#include <memory>
#include <span>
#include <sstream>
#include <utility>

using namespace geode::prelude;

namespace pspxmb {
namespace {

constexpr char const* kAssetDirName = "psp_xmb";
constexpr char const* kFallbackFont = "chatFont.fnt";

constexpr ccColor3B kMonthlyFallback[12] = {
    { 88, 164, 232 }, // Jan
    { 226, 104, 144 }, // Feb
    { 112, 205, 138 }, // Mar
    { 235, 186, 82 }, // Apr
    { 178, 130, 242 }, // May
    { 74, 194, 214 }, // Jun
    { 242, 132, 98 }, // Jul
    { 240, 198, 108 }, // Aug
    { 118, 148, 245 }, // Sep
    { 234, 142, 86 }, // Oct
    { 168, 180, 198 }, // Nov
    { 226, 116, 154 }, // Dec
};

uint64_t fnv1a(std::span<uint8_t const> data) {
    uint64_t hash = 1469598103934665603ULL;
    for (uint8_t byte : data) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

uint64_t fnv1a(std::string_view data) {
    return fnv1a(std::span<uint8_t const>(
        reinterpret_cast<uint8_t const*>(data.data()), data.size()
    ));
}

void hashCombine(uint64_t& hash, std::span<uint8_t const> data) {
    for (uint8_t byte : data) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
}

void hashCombine(uint64_t& hash, std::string_view data) {
    hashCombine(hash, std::span<uint8_t const>(
        reinterpret_cast<uint8_t const*>(data.data()), data.size()
    ));
}

std::string hex64(uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setfill('0') << std::setw(16) << value;
    return out.str();
}

std::vector<std::string> splitLines(std::string const& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start <= text.size()) {
        auto end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        if (end == text.size()) break;
        start = end + 1;
    }
    return lines;
}

bool isSafeRelativeFile(std::string_view name) {
    if (name.empty()) return false;
    if (name.find("..") != std::string_view::npos) return false;
    if (name.front() == '/' || name.front() == '\\') return false;
    if (name.find(':') != std::string_view::npos) return false;
    return true;
}

// Packaged PSP XMB art from the mod's resources/png/ directory (flattened to
// the resource root by the Geode packager). These are used when the optional
// local override in psp_xmb/icons/ is not present. Keys are the logical icon
// names requested by PSPXMBMenu.
struct PackedIconRule {
    std::string_view icon;
    std::string_view file;
};

constexpr PackedIconRule kPackedIconRules[] = {
    // Category bar icons
    { "play",    "tex_game.32bit.png" },
    { "profile", "tex_cert.32bit.png" },
    { "theme",   "tex_cnf_theme.32bit.png" },
    { "system",  "tex_system.32bit.png" },

    // Submenu icons (shown for the active row)
    { "sub_official-levels", "tex_umd.32bit.png" },
    { "sub_search-online",   "tex_browser.32bit.png" },
    { "sub_creator-hub",     "tex_network.32bit.png" },
    { "sub_icon-garage",     "tex_cnf_theme.32bit.png" },
    { "sub_my-profile",      "tex_cert.32bit.png" },
    { "sub_player-info",     "tex_savedata.32bit.png" },
    { "sub_monthly",         "tex_cnf_theme.32bit.png" },
    { "sub_classic-blue",    "tex_cnf_theme.32bit.png" },
    { "sub_midnight",        "tex_cnf_theme.32bit.png" },
    { "sub_ruby-red",        "tex_cnf_theme.32bit.png" },
    { "sub_emerald",         "tex_cnf_theme.32bit.png" },
    { "sub_sunset-gold",     "tex_cnf_theme.32bit.png" },
    { "sub_game-options",    "tex_cnf_psp.32bit.png" },
    { "sub_reload-assets",   "tex_update.32bit.png" },
    { "sub_replay-startup",  "tex_cnf_update.32bit.png" },
    { "sub_about",           "tex_manual.32bit.png" },
};

std::string_view packedIconFile(std::string_view iconName) {
    // Every official/main level row in the in-XMB level selection shares the
    // UMD disc icon.
    if (iconName.starts_with("sub_main-level-")) {
        return "tex_umd.32bit.png";
    }
    if (iconName.starts_with("sub_search-")) {
        return "tex_browser.32bit.png";
    }
    for (auto const& rule : kPackedIconRules) {
        if (rule.icon == iconName) return rule.file;
    }
    return {};
}

cocos2d::CCSprite* decodeSprite(std::vector<uint8_t>&& bytes,
                                std::string_view label) {
    if (bytes.empty() || bytes.size() > 0x7fffffffULL) return nullptr;

    auto image = std::make_unique<cocos2d::CCImage>();
    if (!image->initWithImageData(
            bytes.data(),
            static_cast<int>(bytes.size())
        )) {
        geode::log::warn("PSP XMB: '{}' is not a decodable image", std::string(label));
        return nullptr;
    }
    if (image->getWidth() == 0 || image->getHeight() == 0) return nullptr;

    auto* texture = new cocos2d::CCTexture2D();
    if (!texture->initWithImage(image.get())) {
        texture->release();
        geode::log::warn("PSP XMB: could not upload texture for '{}'", std::string(label));
        return nullptr;
    }
    texture->setAntiAliasTexParameters();

    auto* sprite = cocos2d::CCSprite::createWithTexture(texture);
    texture->release();
    return sprite;
}

} // namespace

XMBAssetLoader& XMBAssetLoader::get() {
    static XMBAssetLoader instance;
    return instance;
}

asp::fs::Path XMBAssetLoader::path(std::string_view relative) const {
    return m_root / std::string(relative);
}

bool XMBAssetLoader::fileExists(std::string_view relative) const {
    return path(relative).exists();
}

int XMBAssetLoader::currentMonthIndex() const {
    std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef GEODE_IS_WINDOWS
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    int month = local.tm_mon;
    if (month < 0 || month > 11) month = 0;
    return month;
}

void XMBAssetLoader::initialize() {
    if (m_initialized) return;
    m_initialized = true;

    m_root = Mod::get()->getConfigDir(true) / kAssetDirName;
    m_fontDir = m_root / "font";

    auto ensureDir = [](asp::fs::Path const& dir) {
        auto result = file::createDirectoryAll(dir);
        if (result.isErr()) {
            geode::log::warn("PSP XMB: could not create directory '{}'", dir.string());
        }
    };

    ensureDir(m_root);
    ensureDir(m_root / "icons");
    ensureDir(m_root / "sfx");
    ensureDir(m_root / "theme");
    ensureDir(m_root / "ui");
    ensureDir(m_fontDir);

    m_stagedSfxDir = Mod::get()->getTempDir() / "psp_xmb_sfx";
    m_stagedFontDir = Mod::get()->getTempDir() / "psp_xmb_font";
    ensureDir(m_stagedSfxDir);
    ensureDir(m_stagedFontDir);

    reload();
}

void XMBAssetLoader::reload() {
    if (!m_initialized) {
        initialize();
        return;
    }

    loadLayout();
    recomputeMonthlyColor();
    stageSfx();

    if (!stageAndValidateFont()) {
        m_fontAvailable = false;
        m_fontName = kFallbackFont;
    }
}

void XMBAssetLoader::loadLayout() {
    m_layout = XMBLayout{};

    auto layoutPath = path("layout.json");
    if (!layoutPath.exists()) return;

    auto jsonResult = file::readJson(layoutPath);
    if (jsonResult.isErr()) {
        geode::log::warn("PSP XMB: layout.json could not be parsed; using defaults");
        return;
    }
    auto const& json = jsonResult.unwrap();
    if (!json.isObject()) {
        geode::log::warn("PSP XMB: layout.json is not a JSON object; using defaults");
        return;
    }

    auto readFloat = [&](char const* key, float& target) {
        auto valueResult = json.get(key);
        if (valueResult.isErr()) return;
        auto doubleResult = valueResult.unwrap().asDouble();
        if (doubleResult.isErr()) return;
        float const value = static_cast<float>(doubleResult.unwrap());
        if (std::isfinite(value)) target = value;
    };
    auto readInt = [&](char const* key, int& target) {
        auto valueResult = json.get(key);
        if (valueResult.isErr()) return;
        auto intResult = valueResult.unwrap().asInt();
        if (intResult.isErr()) return;
        int64_t const value = intResult.unwrap();
        if (value >= -100000 && value <= 100000) target = static_cast<int>(value);
    };

    readFloat("focusX", m_layout.focusX);
    readFloat("categorySpacing", m_layout.categorySpacing);
    readFloat("iconBarY", m_layout.iconBarY);
    readFloat("activeIconSize", m_layout.activeIconSize);
    readFloat("inactiveIconSize", m_layout.inactiveIconSize);
    readFloat("categoryLabelY", m_layout.categoryLabelY);
    readFloat("categoryLabelHeight", m_layout.categoryLabelHeight);
    readFloat("aboveFirstY", m_layout.aboveFirstY);
    readFloat("aboveSpacing", m_layout.aboveSpacing);
    readInt("maxAboveItems", m_layout.maxAboveItems);
    readFloat("activeItemY", m_layout.activeItemY);
    readFloat("highlightWidth", m_layout.highlightWidth);
    readFloat("highlightHeight", m_layout.highlightHeight);
    readFloat("itemLabelHeight", m_layout.itemLabelHeight);
    readFloat("subtitleY", m_layout.subtitleY);
    readFloat("subtitleHeight", m_layout.subtitleHeight);
    readFloat("upcomingFirstY", m_layout.upcomingFirstY);
    readFloat("upcomingSpacing", m_layout.upcomingSpacing);
    readInt("maxBelowItems", m_layout.maxBelowItems);
    readFloat("itemIconSize", m_layout.itemIconSize);
    readFloat("hudY", m_layout.hudY);
    readFloat("hudRight", m_layout.hudRight);
    readFloat("hudLabelHeight", m_layout.hudLabelHeight);
    readFloat("hudClockHeight", m_layout.hudClockHeight);
    readFloat("hairlineTopY", m_layout.hairlineTopY);
    readFloat("hairlineBottomY", m_layout.hairlineBottomY);
    readFloat("hairlineLeftX", m_layout.hairlineLeftX);
    readFloat("hairlineRightX", m_layout.hairlineRightX);
    readFloat("legendY", m_layout.legendY);
    readFloat("legendHeight", m_layout.legendHeight);
    readFloat("globalScale", m_layout.globalScale);

    m_layout.categorySpacing = std::clamp(m_layout.categorySpacing, 12.0f, 240.0f);
    m_layout.activeIconSize = std::clamp(m_layout.activeIconSize, 8.0f, 160.0f);
    m_layout.inactiveIconSize = std::clamp(m_layout.inactiveIconSize, 4.0f, 160.0f);
    m_layout.categoryLabelHeight = std::clamp(m_layout.categoryLabelHeight, 3.0f, 48.0f);
    m_layout.aboveSpacing = std::clamp(m_layout.aboveSpacing, 6.0f, 80.0f);
    m_layout.highlightWidth = std::clamp(m_layout.highlightWidth, 40.0f, 480.0f);
    m_layout.highlightHeight = std::clamp(m_layout.highlightHeight, 8.0f, 100.0f);
    m_layout.itemLabelHeight = std::clamp(m_layout.itemLabelHeight, 3.0f, 48.0f);
    m_layout.subtitleHeight = std::clamp(m_layout.subtitleHeight, 3.0f, 48.0f);
    m_layout.upcomingSpacing = std::clamp(m_layout.upcomingSpacing, 6.0f, 80.0f);
    m_layout.maxAboveItems = std::clamp(m_layout.maxAboveItems, 0, 6);
    m_layout.maxBelowItems = std::clamp(m_layout.maxBelowItems, 0, 6);
    m_layout.itemIconSize = std::clamp(m_layout.itemIconSize, 0.0f, 40.0f);
    m_layout.hudLabelHeight = std::clamp(m_layout.hudLabelHeight, 3.0f, 32.0f);
    m_layout.hudClockHeight = std::clamp(m_layout.hudClockHeight, 3.0f, 32.0f);
    m_layout.legendHeight = std::clamp(m_layout.legendHeight, 3.0f, 32.0f);
    m_layout.globalScale = std::clamp(m_layout.globalScale, 0.25f, 4.0f);
}

cocos2d::CCSprite* XMBAssetLoader::createSpriteFromFile(
    asp::fs::Path const& filePath,
    std::string_view label
) const {
    auto bytesResult = file::readBinary(filePath);
    if (bytesResult.isErr()) return nullptr;

    auto bytes = std::move(bytesResult.unwrap());
    return decodeSprite(std::move(bytes), label);
}

cocos2d::CCSprite* XMBAssetLoader::createSprite(std::string_view relative) const {
    return createSpriteFromFile(path(relative), relative);
}

cocos2d::CCSprite* XMBAssetLoader::createIcon(std::string_view name) const {
    // Local override in <config>/<mod id>/psp_xmb/icons/ always wins.
    std::string relative = "icons/";
    relative.append(name);
    relative.append(".png");
    if (auto* sprite = createSprite(relative)) {
        return sprite;
    }

    // Built-in PSP art shipped in the mod's resources/ directory. The Geode
    // packager flattens resource paths, so normally the files sit at the
    // resource root; also accept a manually installed png/ subfolder.
    if (auto const packedFile = packedIconFile(name); !packedFile.empty()) {
        auto const resourceDir = Mod::get()->getResourcesDir();
        std::string const fileName(packedFile);
        if (auto* sprite = createSpriteFromFile(resourceDir / fileName, packedFile)) {
            return sprite;
        }
        return createSpriteFromFile(resourceDir / "png" / fileName, packedFile);
    }
    return nullptr;
}

cocos2d::CCSprite* XMBAssetLoader::createUiSprite(std::string_view name) const {
    std::string relative = "ui/";
    relative.append(name);
    relative.append(".png");
    return createSprite(relative);
}

cocos2d::ccColor3B XMBAssetLoader::monthlyFallbackColor(int monthIndex) const {
    if (monthIndex < 0 || monthIndex > 11) monthIndex = 0;
    return kMonthlyFallback[monthIndex];
}

bool XMBAssetLoader::readMonthlySwatch(int monthIndex, cocos2d::ccColor3B& out) const {
    if (monthIndex < 0 || monthIndex > 11) return false;

    auto bytesResult = file::readBinary(path("theme/01-12.png"));
    if (bytesResult.isErr()) return false;

    auto bytes = std::move(bytesResult.unwrap());
    if (bytes.empty() || bytes.size() > 0x7fffffffULL) return false;

    cocos2d::CCImage image;
    if (!image.initWithImageData(bytes.data(), static_cast<int>(bytes.size()))) {
        return false;
    }

    int const width = static_cast<int>(image.getWidth());
    int const height = static_cast<int>(image.getHeight());
    unsigned char* pixels = image.getData();
    if (width <= 0 || height <= 0 || pixels == nullptr) return false;

    bool const horizontal = width >= height;
    int x = 0;
    int y = 0;
    if (horizontal) {
        int const swatchWidth = width / 12;
        if (swatchWidth <= 0) return false;
        x = monthIndex * swatchWidth + swatchWidth / 2;
        y = height / 2;
    }
    else {
        int const swatchHeight = height / 12;
        if (swatchHeight <= 0) return false;
        x = width / 2;
        y = monthIndex * swatchHeight + swatchHeight / 2;
    }

    if (x < 0 || x >= width || y < 0 || y >= height) return false;

    std::size_t const pixelCount = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    std::size_t const index = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
    if (pixelCount == 0 || index + 3 >= pixelCount * 4) return false;

    if (pixels[index + 3] < 8) return false;

    out = cocos2d::ccColor3B{ pixels[index], pixels[index + 1], pixels[index + 2] };
    return true;
}

bool XMBAssetLoader::monthlySwatchExists() const {
    return path("theme/01-12.png").exists();
}

void XMBAssetLoader::recomputeMonthlyColor() {
    int const month = currentMonthIndex();
    cocos2d::ccColor3B sampled{};
    if (readMonthlySwatch(month, sampled)) {
        m_monthlyColor = sampled;
        m_monthlyFromImage = true;
    }
    else {
        m_monthlyColor = monthlyFallbackColor(month);
        m_monthlyFromImage = false;
    }
}

void XMBAssetLoader::stageSfx() {
    m_sfxPaths.clear();

    static constexpr std::string_view kSfxNames[] = {
        "boot", "move", "move_up", "move_down", "up", "down",
        "confirm", "cancel", "option", "launch", "launch_lvl",
    };
    for (auto const& name : kSfxNames) {
        std::string relative = "sfx/";
        relative.append(name);
        relative.append(".wav");
        auto source = path(relative);
        if (!source.exists()) continue;

        auto bytesResult = file::readBinary(source);
        if (bytesResult.isErr()) {
            geode::log::warn("PSP XMB: could not read '{}'", relative);
            continue;
        }
        auto bytes = std::move(bytesResult.unwrap());
        if (bytes.empty()) continue;

        uint64_t hash = fnv1a(bytes);
        std::string fileName = "psp_xmb_";
        fileName.append(name);
        fileName.push_back('_');
        fileName.append(hex64(hash));
        fileName.append(".wav");

        auto staged = m_stagedSfxDir / fileName;
        if (!staged.exists()) {
            auto writeResult = file::writeBinarySafe(staged, std::span<uint8_t const>(bytes));
            if (writeResult.isErr()) {
                geode::log::warn("PSP XMB: could not stage '{}' for FMOD", relative);
                m_sfxPaths[std::string(name)] = source.string();
                continue;
            }
        }
        m_sfxPaths[std::string(name)] = staged.string();
    }

    auto getStaged = [&](std::string_view name) -> std::string {
        auto it = m_sfxPaths.find(std::string(name));
        return it == m_sfxPaths.end() ? std::string{} : it->second;
    };
    auto setIfMissing = [&](std::string_view name, std::string const& value) {
        if (value.empty()) return;
        auto key = std::string(name);
        if (m_sfxPaths.find(key) == m_sfxPaths.end()) {
            m_sfxPaths[key] = value;
        }
    };
    auto packedSfx = [&](std::string_view fileName) -> std::string {
        auto packed = Mod::get()->getResourcesDir() / std::string(fileName);
        if (!packed.exists()) return {};
        return packed.string();
    };

    // Bundled OGG cues in resources/ are the built-in defaults. Local WAVs in
    // psp_xmb/sfx/ keep overriding them; the legacy move.wav still drives both
    // movement directions when present.
    setIfMissing("boot", packedSfx("intro.ogg"));

    setIfMissing("launch", getStaged("launch_lvl"));
    setIfMissing("launch", packedSfx("launch_lvl.ogg"));
    setIfMissing("launch_lvl", packedSfx("launch_lvl.ogg"));

    setIfMissing("up", getStaged("up"));
    setIfMissing("up", packedSfx("up.ogg"));
    setIfMissing("down", getStaged("down"));
    setIfMissing("down", packedSfx("down.ogg"));

    setIfMissing("move_up", getStaged("move"));
    setIfMissing("move_up", getStaged("up"));
    setIfMissing("move_up", packedSfx("up.ogg"));

    setIfMissing("move_down", getStaged("move"));
    setIfMissing("move_down", getStaged("down"));
    setIfMissing("move_down", packedSfx("down.ogg"));

    setIfMissing("move", getStaged("move_up"));
    setIfMissing("move", packedSfx("up.ogg"));

    setIfMissing("confirm", packedSfx("up.ogg"));
    setIfMissing("cancel", packedSfx("cancel.ogg"));
    setIfMissing("option", packedSfx("up.ogg"));
}

std::string XMBAssetLoader::sfxPath(std::string_view name) const {
    auto it = m_sfxPaths.find(std::string(name));
    if (it == m_sfxPaths.end()) return {};
    return it->second;
}

bool XMBAssetLoader::stageAndValidateFont() {
    m_fontAvailable = false;
    m_fontName = kFallbackFont;

    auto fntPath = m_fontDir / "xmb.fnt";
    if (!fntPath.exists()) return false;

    auto fntResult = file::readString(fntPath);
    if (fntResult.isErr()) return false;
    std::string const fnt = std::move(fntResult.unwrap());
    if (fnt.empty() || fnt.find("<font") != std::string::npos) return false;
    if (fnt.find("char id=") == std::string::npos) return false;

    auto lines = splitLines(fnt);

    struct PageInfo {
        std::string oldName;
        std::string newName;
        std::vector<uint8_t> bytes;
    };
    std::vector<PageInfo> pages;

    for (auto const& line : lines) {
        if (line.rfind("page ", 0) != 0) continue;
        auto filePos = line.find("file=\"");
        if (filePos == std::string::npos) continue;
        auto nameStart = filePos + 6;
        auto nameEnd = line.find('"', nameStart);
        if (nameEnd == std::string::npos) continue;
        std::string oldName = line.substr(nameStart, nameEnd - nameStart);
        if (!isSafeRelativeFile(oldName)) return false;

        auto pagePath = m_fontDir / oldName;
        if (!pagePath.exists()) {
            geode::log::warn("PSP XMB: BMFont page '{}' is missing; using chatFont.fnt", oldName);
            return false;
        }
        auto pageResult = file::readBinary(pagePath);
        if (pageResult.isErr()) return false;
        auto pageBytes = std::move(pageResult.unwrap());
        if (pageBytes.empty()) return false;

        pages.push_back(PageInfo{ oldName, {}, std::move(pageBytes) });
    }

    if (pages.empty()) return false;

    uint64_t hash = fnv1a(fnt);
    for (auto const& page : pages) hashCombine(hash, std::span<uint8_t const>(page.bytes));
    std::string const stem = "xmb_" + hex64(hash);

    for (std::size_t i = 0; i < pages.size(); ++i) {
        pages[i].newName = stem + "_" + std::to_string(i) + ".png";
    }

    std::string rewritten;
    rewritten.reserve(fnt.size() + pages.size() * 24);
    std::size_t nextPage = 0;
    for (auto const& line : lines) {
        if (line.rfind("page ", 0) == 0 && nextPage < pages.size()) {
            auto filePos = line.find("file=\"");
            if (filePos != std::string::npos) {
                auto nameStart = filePos + 6;
                auto nameEnd = line.find('"', nameStart);
                if (nameEnd != std::string::npos) {
                    std::string updated = line.substr(0, nameStart);
                    updated.append(pages[nextPage].newName);
                    updated.append(line.substr(nameEnd));
                    rewritten.append(updated);
                    rewritten.push_back('\n');
                    ++nextPage;
                    continue;
                }
            }
        }
        rewritten.append(line);
        rewritten.push_back('\n');
    }
    if (nextPage != pages.size()) return false;

    auto fntOut = m_stagedFontDir / (stem + ".fnt");
    bool writeOk = true;
    if (!fntOut.exists()) {
        auto writeResult = file::writeStringSafe(fntOut, rewritten);
        if (writeResult.isErr()) writeOk = false;
    }
    if (!fntOut.exists()) writeOk = false;

    for (auto const& page : pages) {
        auto pageOut = m_stagedFontDir / page.newName;
        if (!pageOut.exists()) {
            auto writeResult = file::writeBinarySafe(
                pageOut, std::span<uint8_t const>(page.bytes)
            );
            if (writeResult.isErr()) writeOk = false;
        }
        if (!pageOut.exists()) writeOk = false;
    }
    if (!writeOk) {
        geode::log::warn("PSP XMB: could not stage BMFont; using chatFont.fnt");
        return false;
    }

    if (!m_fontSearchPathAdded) {
        cocos2d::CCFileUtils::sharedFileUtils()->addSearchPath(m_stagedFontDir.string().c_str());
        m_fontSearchPathAdded = true;
    }

    std::string const fntName = stem + ".fnt";
    auto* probe = cocos2d::CCLabelBMFont::create("A0", fntName.c_str());
    if (!probe || probe->getContentSize().width <= 0.5f) {
        geode::log::warn("PSP XMB: BMFont failed its validation probe; using chatFont.fnt");
        return false;
    }

    m_fontAvailable = true;
    m_fontName = fntName;
    geode::log::info("PSP XMB: using custom BMFont '{}'", fntName);
    return true;
}

} // namespace pspxmb
