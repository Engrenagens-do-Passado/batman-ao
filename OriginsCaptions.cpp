#include "OriginsCaptions.h"
#include "OriginsString.h"
#include <HelenHook/CaptionRenderer.h>
#include <HelenHook/D3d9CaptionPanel.h>
#include <HelenHook/Log.h>
#include <wrl/client.h>
#include <array>
#include <system_error>

namespace {
    /** @brief Stable HelenHook config values, independent of the game's voice bank and movie order. */
    constexpr std::array Languages{"auto", "pt-BR", "en", "fr", "it", "de", "es-ES", "es-419", "pl", "ru", "ja", "ko"};

    /** @brief A single line has one counterpart. Split recordings must agree on every boundary. */
    bool Aligned(const std::vector<helen::CaptionCue>& source, const std::vector<helen::CaptionCue>& target) {
        if (source.size() != target.size()) { return false; }
        if (source.size() == 1) { return true; }
        for (std::size_t i = 0; i < source.size(); ++i) {
            if (source[i].Start != target[i].Start) { return false; }
        }
        return true;
    }

    /** @brief Collapse the HUD's line breaks without changing dialogue punctuation or case. */
    std::wstring Normalize(std::wstring_view text) {
        std::wstring result;
        bool gap = false;
        for (wchar_t unit : text) {
            if (unit == L' ' || unit == L'\r' || unit == L'\n' || unit == L'\t') {
                gap = !result.empty();
            } else {
                if (gap) { result.push_back(L' '); }
                gap = false;
                result.push_back(unit);
            }
        }
        return result;
    }
}

helen::OriginsCaptions::OriginsCaptions(const std::filesystem::path& file, int hud, int language,
    std::optional<ArkhamCaptionStyle> presentation, Edition game) : Game(game), Presentation(std::move(presentation)) {
    if (Game == Edition::City3718300 && (hud != 2 || (language != 1 && language != 2))) {
        throw std::invalid_argument("City requires English HUD and English or PT-BR captions");
    }
    if (hud == 0 && language == 0) {
        Index(file, "en", "en");
        Index(file, "pt-BR", "pt-BR");
    } else if (hud > 0 && language >= 0) {
        Index(file, Languages.at(hud), Languages.at(language == 0 ? hud : language));
    } else {
        throw std::invalid_argument("Explicit subtitle language requires a HUD locale");
    }
    if (Session) { throw std::logic_error("Duplicate Origins session"); }
    Session = this;
}

helen::OriginsCaptions::~OriginsCaptions() {
    Session = nullptr;
}

void helen::OriginsCaptions::Index(const std::filesystem::path& file, const char* locale, const char* language) {
    const bool city = Game == Edition::City3718300;
    const char* title = city ? "batman-arkham-city" : "batman-arkham-origins";
    const char* build = city ? "steam-3718300" : "steam-243683";
    const auto tracks = CaptionCatalog::ReadTriggered(file, title, build, locale);
    if (tracks.empty()) { throw std::runtime_error("Missing HUD dialogue"); }
    std::optional<CaptionCatalog::Tracks> translations;
    if (std::string_view(locale) != language) {
        translations = CaptionCatalog::ReadTriggered(file, title, build, language);
        if (translations->empty()) { throw std::runtime_error("Missing HUD translation"); }
    }
    const auto& destination = translations ? *translations : tracks;
    if (city) {
        const auto sample = destination.find(L"dialogue:Church_B1_Ch2.upk#4697");
        if (sample != destination.end() && sample->second.size() == 1 && sample->second.front().Speaker) {
            Example = sample->second.front();
            Example->Text.insert(0, std::string_view(language) == "pt-BR" ? L"[PR\u00c9VIA] " : L"[PREVIEW] ");
        }
    }
    for (const auto& [id, cues] : tracks) {
        if (!id.starts_with(L"dialogue:")) { throw std::runtime_error("Unexpected Origins event"); }
        const auto found = destination.find(id);
        const bool aligned = found != destination.end() && Aligned(cues, found->second);
        for (std::size_t i = 0; i < cues.size(); ++i) {
            const CaptionCue& cue = cues[i];
            const CaptionCue* translated = aligned ? &found->second[i] : nullptr;
            std::wstring key = Normalize(cue.Text);
            if (key.empty()) { throw std::runtime_error("Empty Origins text"); }
            AddLine(key, translated);
            // Blackgate submits "Batman: <line>". Keep the full label as part of the
            // lookup so an unrelated speaker cannot claim the same dialogue.
            if (cue.Speaker) { AddLine(Normalize(cue.Speaker->Name + L": " + key), translated); }
        }
    }
    Logf(L"[%ls] locale=%hs display=%hs tracks=%zu cumulative=%zu", Tag(), locale, language, tracks.size(), Lines.size());
}

void helen::OriginsCaptions::AddLine(const std::wstring& key, const CaptionCue* cue) {
    const auto inserted = Lines.try_emplace(key);
    auto& existing = inserted.first->second;
    if (!cue) {
        existing.reset();
    } else if (inserted.second) {
        existing = *cue;
    } else if (existing && Normalize(existing->Text) != Normalize(cue->Text)) {
        existing.reset();
    } else if (existing && existing->Speaker && (!cue->Speaker || existing->Speaker->Name != cue->Speaker->Name ||
               existing->Speaker->Rgb != cue->Speaker->Rgb)) {
        existing->Speaker.reset();
    }
    if (existing && cue && existing->CatalogEvent != cue->CatalogEvent) { existing->CatalogEvent.reset(); }
}

void helen::OriginsCaptions::ChangeStyle(const ArkhamCaptionStyle& style) {
    std::lock_guard guard(Gate);
    const auto previous = Presentation;
    Presentation = style;
    try {
        if (Active && Width && Height) { Paint(*Active); }
        else if (ExampleUntil && Example) { Paint(*Example); }
    } catch (...) {
        Presentation = previous;
        throw;
    }
}

bool helen::OriginsCaptions::Preview() {
    std::lock_guard guard(Gate);
    if (!Example || Failed || !Width || !Height || Active || !LastNative.empty()) { return false; }
    Paint(*Example);
    Logf(L"[%ls] caption preview started", Tag());
    ExampleUntil = std::chrono::steady_clock::now() + std::chrono::seconds(6);
    return true;
}

void helen::OriginsCaptions::Paint(const CaptionCue& cue) {
    const HRESULT status = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(status) && status != RPC_E_CHANGED_MODE) { throw std::system_error(status, std::system_category()); }
    try {
        CaptionRenderer renderer(Width * 4 / 5, Height * 3 / 5);
        const CaptionStyle style = Presentation ? Presentation->AtHeight(Height) :
            CaptionStyle{ArkhamCaptionStyle::Font(), Height / 26.0, 0.75, true, true};
        // The game already chose the current phrase, including any delay within the recording.
        Panel = renderer.Render(std::span(&cue, 1), cue.Start, style);
    } catch (...) {
        if (SUCCEEDED(status)) { CoUninitialize(); }
        throw;
    }
    if (SUCCEEDED(status)) { CoUninitialize(); }
    if (!Panel) { throw std::runtime_error("Empty Origins panel"); }
}

const helen::OriginsString* helen::OriginsCaptions::Select(const OriginsString* value, int channel) noexcept {
    static_assert(sizeof(OriginsString) == 12);
    static constexpr OriginsString empty{nullptr, 0, 0};
    if (!Session || !value) { return value; }
    OriginsCaptions& owner = *Session;
    std::lock_guard guard(owner.Gate);
    if (owner.Failed) { return value; }
    try {
        if (value->Count < 0 || value->Count > value->Capacity || value->Count > 4096 ||
            (value->Count > 0 && (!value->Data || value->Data[value->Count - 1] != 0))) {
            throw std::runtime_error("Unexpected Origins FString layout");
        }
        const std::wstring key = value->Count > 1 ? Normalize(std::wstring_view(value->Data, value->Count - 1)) : L"";
        // City refreshes the empty HUD even at the title screen. Only speech supersedes a preview.
        if (key.empty() && owner.ExampleUntil) { return value; }
        owner.ExampleUntil.reset();
        const auto match = owner.Lines.find(key);
        if (match == owner.Lines.end() || !match->second || !owner.Width) {
            if (owner.Active || (!key.empty() && owner.LastNative != key)) {
                Logf(L"[%ls] native channel=%d length=%zu width=%u", owner.Tag(), channel, key.size(), owner.Width);
            }
            owner.LastNative = key;
            owner.Active = nullptr;
            owner.Panel.reset();
            return value;
        }
        const CaptionCue& cue = *match->second;
        if (owner.Active != &cue) {
            owner.Paint(cue);
            owner.LastNative.clear();
            owner.Active = &cue;
            Logf(L"[%ls] selected channel=%d length=%zu speaker=%ls catalog=%ls", owner.Tag(), channel, key.size(),
                 cue.Speaker ? cue.Speaker->Name.c_str() : L"(unknown)", cue.CatalogKey());
        }
        return &empty;
    } catch (const std::exception& error) {
        owner.Failed = true;
        Logf(L"[%ls] subtitle selection failed: %hs", owner.Tag(), error.what());
        return value;
    }
}

void helen::OriginsCaptions::Present(IDirect3DDevice9& device) noexcept {
    if (!Session) { return; }
    OriginsCaptions& owner = *Session;
    std::lock_guard guard(owner.Gate);
    if (owner.Failed) { return; }
    try {
        if (owner.ExampleUntil && std::chrono::steady_clock::now() >= *owner.ExampleUntil) {
            owner.ExampleUntil.reset();
            owner.Panel.reset();
        }
        Microsoft::WRL::ComPtr<IDirect3DSurface9> back;
        D3DSURFACE_DESC desc{};
        if (FAILED(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || FAILED(back->GetDesc(&desc))) {
            throw std::runtime_error("Origins back buffer unavailable");
        }
        if (desc.Width != owner.Width || desc.Height != owner.Height) {
            owner.Width = desc.Width;
            owner.Height = desc.Height;
            Logf(L"[%ls] D3D9 viewport=%ux%u", owner.Tag(), desc.Width, desc.Height);
            if (owner.Active) { owner.Paint(*owner.Active); }
            else if (owner.ExampleUntil && owner.Example) { owner.Paint(*owner.Example); }
        }
        if (!owner.Panel) { return; }
        const HRESULT result = D3d9CaptionPanel::Draw(device, *owner.Panel, desc.Width, desc.Height);
        if (FAILED(result)) { throw std::system_error(result, std::system_category()); }
    } catch (const std::exception& error) {
        owner.Failed = true;
        Logf(L"[%ls] presentation failed: %hs", owner.Tag(), error.what());
    }
}

/** @brief Forward a verified Origins subtitle argument without modifying or freeing the game's FString. */
extern "C" __declspec(dllexport) const helen::OriginsString* __cdecl HelenOriginsSubtitle(
    const helen::OriginsString* value, int channel) noexcept {
    return helen::OriginsCaptions::Select(value, channel);
}

/** @brief Accept only City GFx subtitle calls. Both wrappers borrow the source until their own copy. */
extern "C" __declspec(dllexport) const helen::OriginsString* __cdecl HelenCitySubtitle(
    const helen::OriginsString* value, int channel) noexcept {
    return helen::OriginsCaptions::Select(value, channel);
}
