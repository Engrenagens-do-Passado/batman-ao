#include "OriginsCaptions.h"
#include "OriginsString.h"
#include <HelenHook/Log.h>
#include <wrl/client.h>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
    using Microsoft::WRL::ComPtr;

    /** @brief Require the test device to support the same D3D9 operations as the game. */
    void Check(HRESULT result) {
        if (FAILED(result)) { throw std::system_error(result, std::system_category()); }
    }

    /** @brief Count nonblack back-buffer pixels after invoking the actual HelenHook presentation callback. */
    std::size_t Draw(IDirect3DDevice9& device, DWORD background = 0xff000000, bool checksum = false) {
        Check(device.Clear(0, nullptr, D3DCLEAR_TARGET, background, 1.0f, 0));
        helen::OriginsCaptions::Present(device);
        ComPtr<IDirect3DSurface9> back;
        ComPtr<IDirect3DSurface9> copy;
        Check(device.GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back));
        Check(device.CreateOffscreenPlainSurface(1280, 720, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &copy, nullptr));
        Check(device.GetRenderTargetData(back.Get(), copy.Get()));
        D3DLOCKED_RECT pixels{};
        Check(copy->LockRect(&pixels, nullptr, D3DLOCK_READONLY));
        std::size_t count = 0;
        for (int y = 0; y < 720; ++y) {
            const auto* row = reinterpret_cast<const DWORD*>(static_cast<const BYTE*>(pixels.pBits) + pixels.Pitch * y);
            for (int x = 0; x < 1280; ++x) {
                if (checksum) { count = count * 16777619u ^ (row[x] & 0xffffff); }
                else if ((row[x] & 0xffffff) != 0) { ++count; }
            }
        }
        Check(copy->UnlockRect());
        return count;
    }

    /** @brief Submit a borrowed, NUL-terminated HUD string and check whether the adapter owns its display. */
    std::size_t Submit(IDirect3DDevice9& device, int channel, const std::wstring& text, bool known) {
        const int length = static_cast<int>(text.size()) + 1;
        const helen::OriginsString value{text.c_str(), length, length};
        const auto* selected = helen::OriginsCaptions::Select(&value, channel);
        const auto count = Draw(device);
        if (known) {
            if (!selected || selected->Count != 0 || count < 100 || value.Count != length) {
                throw std::runtime_error("Known phrase failed to draw, lit pixels=" + std::to_string(count));
            }
        } else if (selected != &value || count != 0) {
            throw std::runtime_error("Unrecognized speaker lost native rendering");
        }
        return count;
    }

    /** @brief Mirror the four HUD separators without folding punctuation, case or other Unicode whitespace. */
    std::wstring NormalizeCatalogInput(std::wstring_view text) {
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

    /** @brief Encode the exact expected log suffix using the runtime logger's UTF-8 representation. */
    std::string CatalogSuffix(std::wstring_view event) {
        const int count = WideCharToMultiByte(CP_UTF8, 0, event.data(), static_cast<int>(event.size()),
                                            nullptr, 0, nullptr, nullptr);
        if (count <= 0) { throw std::runtime_error("Cannot encode expected catalog identity"); }
        std::string encoded(static_cast<std::size_t>(count), '\0');
        if (WideCharToMultiByte(CP_UTF8, 0, event.data(), static_cast<int>(event.size()),
                                encoded.data(), count, nullptr, nullptr) != count) {
            throw std::runtime_error("Cannot encode catalog identity suffix");
        }
        return " catalog=" + encoded + "\r\n";
    }

    /** @brief Check only the new selection log, clearing the prior active caption before each submission. */
    void VerifyCatalogSubmission(IDirect3DDevice9& device, const std::wstring& input, std::wstring_view event) {
        Submit(device, 1, L"", false);
        const std::uintmax_t offset = std::filesystem::file_size(helen::GetLogPath());
        // A collision may consist entirely of punctuation. Require visible ink without a sentence-size threshold.
        const int length = static_cast<int>(input.size()) + 1;
        const helen::OriginsString value{input.c_str(), length, length};
        const auto* selected = helen::OriginsCaptions::Select(&value, 1);
        if (!selected || selected->Count != 0 || value.Count != length || Draw(device) == 0) {
            throw std::runtime_error("Catalog match did not replace native text with visible pixels");
        }
        std::ifstream stream(helen::GetLogPath(), std::ios::binary);
        if (!stream) { throw std::runtime_error("Cannot read subtitle selection log"); }
        stream.seekg(static_cast<std::streamoff>(offset));
        const std::string appended((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        if (appended.find(" selected channel=") == std::string::npos || !appended.ends_with(CatalogSuffix(event))) {
            throw std::runtime_error("Subtitle selection logged an incorrect catalog identity");
        }
    }

    /** @brief Exercise real unique and colliding event keys through the shared City/Origins selection path. */
    void VerifyCatalogIdentity(IDirect3DDevice9& device, const wchar_t* database,
                               helen::OriginsCaptions::Edition edition) {
        const bool city = edition == helen::OriginsCaptions::Edition::City3718300;
        const auto tracks = helen::CaptionCatalog::ReadTriggered(database,
            city ? "batman-arkham-city" : "batman-arkham-origins",
            city ? "steam-3718300" : "steam-243683", "en");
        std::map<std::wstring, std::set<std::wstring>> events;
        std::map<std::wstring, std::set<std::wstring>> destinations;
        for (const auto& [id, cues] : tracks) {
            for (const helen::CaptionCue& cue : cues) {
                const std::wstring text = NormalizeCatalogInput(cue.Text);
                std::vector<std::wstring> keys{text};
                if (cue.Speaker) { keys.push_back(NormalizeCatalogInput(cue.Speaker->Name + L": " + text)); }
                for (const std::wstring& key : keys) {
                    events[key].insert(id);
                    destinations[key].insert(text);
                }
            }
        }
        helen::OriginsCaptions session(database, 2, 2, std::nullopt, edition);
        Draw(device);
        bool checkedUnique = false;
        bool checkedCollision = false;
        for (const auto& [key, ids] : events) {
            if (destinations.at(key).size() != 1 || key.size() > 120) { continue; }
            if (!checkedUnique && ids.size() == 1) {
                VerifyCatalogSubmission(device, key, *ids.begin());
                checkedUnique = true;
            } else if (!checkedCollision && ids.size() > 1) {
                VerifyCatalogSubmission(device, key, L"ambiguous");
                checkedCollision = true;
            }
            if (checkedUnique && checkedCollision) { break; }
        }
        if (!checkedUnique || !checkedCollision) {
            throw std::runtime_error("Catalog fixture must contain a short unique and shared dialogue input");
        }
        std::cout << "PASS catalog identity: unique event and identical-text event collisions\n";
    }

    /** @brief Draw a real translated Blackgate line over gray so every opacity level is observable. */
    std::size_t Styled(IDirect3DDevice9& device, const wchar_t* file, const std::wstring& text,
                       const helen::ArkhamCaptionStyle& style) {
        helen::OriginsCaptions session(file, 2, 1, style);
        Draw(device);
        Submit(device, 1, text, true);
        const auto sample = Draw(device, 0xff777777, true);
        const helen::OriginsString empty{nullptr, 0, 0};
        if (helen::OriginsCaptions::Select(&empty, 1) != &empty || Draw(device) != 0) {
            throw std::runtime_error("Styled caption remained after clear");
        }
        return sample;
    }

    /** @brief Exercise both City wrappers with a real HUD phrase, translation, unknown label and empty clear. */
    void VerifyCity(IDirect3DDevice9& device, const wchar_t* database) {
        using Edition = helen::OriginsCaptions::Edition;
        const auto english = helen::CaptionCatalog::ReadTriggered(database, "batman-arkham-city", "steam-3718300", "en");
        const auto& sample = english.at(L"dialogue:Church_B1_Ch2.upk#4697").front();
        const helen::ArkhamCaptionStyle style(2, 3, 1, 1);
        const std::wstring named = sample.Speaker.value().Name + L":\r\n" + sample.Text;
        std::size_t first = 0;
        for (int language : {2, 1}) {
            helen::OriginsCaptions session(database, 2, language, style, Edition::City3718300);
            if (Draw(device) != 0) { throw std::runtime_error("Live mode rendered a preview"); }
            if (!session.Preview() || Draw(device) == 0) { throw std::runtime_error("Missing requested example"); }
            const helen::OriginsString silent{L"", 1, 1};
            for (int channel : {1, 2}) {
                if (helen::OriginsCaptions::Select(&silent, channel) != &silent || !Draw(device)) {
                    throw std::runtime_error("Empty HUD interrupted preview");
                }
            }
            Submit(device, 1, L"Invalid speaker: " + sample.Text, false);
            Submit(device, 1, L"", false);
            if (!session.Preview()) { throw std::runtime_error("Cannot reopen preview after clear"); }
            for (int channel : {1, 2}) {
                Submit(device, channel, named, true);
                if (session.Preview()) { throw std::runtime_error("Preview replaced real dialogue"); }
                const auto pixels = Draw(device, 0xff777777, true);
                Submit(device, channel, sample.Text, true);
                if (pixels != Draw(device, 0xff777777, true)) {
                    throw std::runtime_error("City label changed an unambiguous translation");
                }
                session.ChangeStyle(helen::ArkhamCaptionStyle(4, 4, 1, 1));
                if (Draw(device, 0xff777777, true) == pixels) {
                    throw std::runtime_error("City active caption ignored live settings");
                }
                session.ChangeStyle(style);
                if (Draw(device, 0xff777777, true) != pixels) {
                    throw std::runtime_error("City live settings could not restore the active caption");
                }
                if (language == 2) { first = pixels; }
                else if (pixels == first) { throw std::runtime_error("City translation unchanged"); }
                Submit(device, channel, L"", false);
                Submit(device, channel, named, true);
                Submit(device, channel, L"Invalid speaker: " + sample.Text, false);
                if (session.Preview()) { throw std::runtime_error("Preview covered unmatched HUD text"); }
            }
        }
        std::cout << "PASS City both channels, EN/PT-BR, exact label, wrong label, initial silence and clear\n";
    }

    /** @brief Compare translated pixels against native display in both directions and reject ambiguous text. */
    void VerifyTranslation(IDirect3DDevice9& device, const wchar_t* database) {
        const auto english = helen::CaptionCatalog::ReadTriggered(database, "batman-arkham-origins", "steam-243683", "en");
        const auto portuguese = helen::CaptionCatalog::ReadTriggered(database, "batman-arkham-origins", "steam-243683", "pt-BR");
        const auto& source = english.at(L"dialogue:Prison_A1_Ch1.upk#634").front();
        const auto& target = portuguese.at(L"dialogue:Prison_A1_Ch1.upk#634").front();
        const std::wstring native = L"Mobster: " + source.Text;
        const std::wstring translated = L"Bandido: " + target.Text;
        const auto standard = Styled(device, database, native, {2, 3, 1, 1});
        const auto hidden = Styled(device, database, native, {2, 3, 0, 0});
        if (standard == hidden || standard == Styled(device, database, native, {2, 3, 1, 0}) ||
            standard == Styled(device, database, native, {2, 4, 1, 1}) ||
            standard == Styled(device, database, native, {3, 3, 1, 1}) ||
            hidden != Styled(device, database, native, {2, 3, 0, 1})) {
            throw std::runtime_error("Size, opacity or speaker policy did not reach the D3D9 back buffer");
        }
        std::cout << "PASS Origins v4 size opacity names colors and clear on translated Blackgate line\n";
        std::size_t enPixels;
        std::size_t ptPixels;
        {
            helen::OriginsCaptions session(database);
            Draw(device);
            enPixels = Submit(device, 1, native, true);
            ptPixels = Submit(device, 1, translated, true);
            if (enPixels == ptPixels) { throw std::runtime_error("Indistinguishable language samples"); }
        }
        {
            helen::OriginsCaptions session(database, 2, 1);
            Draw(device);
            if (Submit(device, 1, native, true) != ptPixels) { throw std::runtime_error("Expected Brazilian Portuguese"); }
            Submit(device, 1, L"Batman: Not now, Alfred.", false);
        }
        {
            helen::OriginsCaptions session(database, 1, 2);
            Draw(device);
            if (Submit(device, 2, translated, true) != enPixels) { throw std::runtime_error("Expected English"); }
        }
    }

    /** @brief Exercise both HUD wrappers and the native handoff without loading a Steam save. */
    void Verify(IDirect3DDevice9& device, const wchar_t* database) {
        const auto tracks = helen::CaptionCatalog::ReadTriggered(database, "batman-arkham-origins", "steam-243683", "pt-BR");
        const auto english = helen::CaptionCatalog::ReadTriggered(database, "batman-arkham-origins", "steam-243683", "en");
        const auto& opening = english.at(L"dialogue:Prison_C1_Anim.upk#59").front().Text;
        const auto& mobster = english.at(L"dialogue:Prison_A1_Ch1.upk#634").front().Text;
        helen::OriginsCaptions session(database);
        if (Draw(device) != 0) { throw std::runtime_error("Unexpected initial caption"); }
        const auto& timed = tracks.at(L"dialogue:Appartment_S1.upk#4711");
        if (timed.size() != 2 || timed.back().Start.count() != 10113) {
            throw std::runtime_error("Recording clock mismatch");
        }
        const std::vector<std::wstring> sample{
            tracks.at(L"dialogue:Prison_A1_Ch1.upk#791").front().Text,
            tracks.at(L"dialogue:Prison_A1_Ch1.upk#588").front().Text,
            timed.front().Text, timed.back().Text
        };
        const helen::OriginsString empty{nullptr, 0, 0};
        const helen::OriginsString unknown{L"unmatched", 10, 10};
        for (int channel : {1, 2}) {
            for (const std::wstring& text : sample) {
                const auto count = Submit(device, channel, text, true);
                std::cout << "channel=" << channel << " pixels=" << count << '\n';
            }
            const auto plain = Submit(device, channel, opening, true);
            if (Submit(device, channel, L"Batman: " + opening, true) != plain) {
                throw std::runtime_error("HUD prefix duplicated the speaker");
            }
            Submit(device, channel, L"Guard: " + opening, false);
            Submit(device, channel, L"Mobster: " + mobster, true);
            Submit(device, channel, L"Guarda da prisão:\r\n" + sample.at(1), true);
            if (helen::OriginsCaptions::Select(&empty, channel) != &empty || Draw(device) != 0) {
                throw std::runtime_error("Silence retained a stale panel");
            }
            if (helen::OriginsCaptions::Select(&unknown, channel) != &unknown || Draw(device) != 0) {
                throw std::runtime_error("Unknown phrase lost native rendering");
            }
        }
    }
}

/** @brief Present to a private windowed D3D9 device and inspect the pixels in the Proton test environment. */
int wmain(int argc, wchar_t** argv) {
    if (argc != 2 && argc != 3) { return 2; }
    try {
        helen::SetLogPath(L"OriginsPanelTests.log");
        ComPtr<IDirect3D9> api;
        api.Attach(Direct3DCreate9(D3D_SDK_VERSION));
        if (!api) { throw std::runtime_error("D3D9 unavailable"); }
        HWND window = CreateWindowW(L"STATIC", L"Origins caption test", WS_POPUP, 0, 0, 1280, 720,
                                    nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) { throw std::runtime_error("Failed to create test window"); }
        D3DPRESENT_PARAMETERS params{};
        params.Windowed = TRUE;
        params.hDeviceWindow = window;
        params.SwapEffect = D3DSWAPEFFECT_DISCARD;
        params.BackBufferWidth = 1280;
        params.BackBufferHeight = 720;
        params.BackBufferFormat = D3DFMT_X8R8G8B8;
        ComPtr<IDirect3DDevice9> device;
        Check(api->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
            D3DCREATE_HARDWARE_VERTEXPROCESSING, &params, &device));
        Verify(*device.Get(), argv[1]);
        VerifyTranslation(*device.Get(), argv[1]);
        VerifyCatalogIdentity(*device.Get(), argv[1], helen::OriginsCaptions::Edition::Origins243683);
        if (argc == 3) {
            VerifyCity(*device.Get(), argv[2]);
            VerifyCatalogIdentity(*device.Get(), argv[2], helen::OriginsCaptions::Edition::City3718300);
        }
        device.Reset();
        DestroyWindow(window);
        helen::Log(L"[test] Panel checks passed");
        return 0;
    } catch (const std::exception& error) {
        helen::Logf(L"[test] Failure: %hs", error.what());
        std::cerr << error.what() << '\n';
        return 1;
    }
}
