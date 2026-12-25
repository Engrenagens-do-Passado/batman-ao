#pragma once
#include <HelenHook/CaptionCatalog.h>
#include <HelenHook/CaptionFrame.h>
#include <HelenHook/ArkhamCaptionStyle.h>
#include <d3d9.h>
#include <mutex>

namespace helen {
    struct OriginsString;

    /** @brief The two verified Win32 HUDs share FString submission but have different catalogs. */
    class OriginsCaptions final {
    public:
        /** @brief Pin both title and edition before constructing the HUD lookup. */
        enum class Edition { Origins243683, City3718300 };

    private:
        /** @brief One session is bound before the verified game entry points can run. */
        inline static OriginsCaptions* Session{};
        /** @brief Fixed by the enabled pack, never inferred from the submitted dialogue. */
        const Edition Game;
        /** @brief Exact HUD strings. A missing value marks an unavailable or ambiguous translation. */
        std::map<std::wstring, std::optional<CaptionCue>, std::less<>> Lines;
        /** @brief Synchronize HUD updates, resize notifications and frame submission. */
        std::mutex Gate;
        /** @brief Selected caption, borrowed from the immutable index until the next HUD event. */
        const CaptionCue* Active{};
        /** @brief Remember an unmatched HUD submission so per-frame repeats do not flood the log. */
        std::wstring LastNative;
        /** @brief Device-independent rendered panel for the current size and line. */
        std::optional<CaptionFrame> Panel;
        /** @brief A labeled local catalog sample is available only for a verified City translation. */
        std::optional<CaptionCue> Example;
        /** @brief Expiry deadline for the sample. A nonempty HUD line takes priority even before this deadline. */
        std::optional<std::chrono::steady_clock::time_point> ExampleUntil;
        /** @brief Only legacy packs use the original viewport-relative 1/26 font height. */
        std::optional<ArkhamCaptionStyle> Presentation;
        /** @brief Last observed viewport width, zero until the D3D9 presentation path has run. */
        unsigned Width{};
        /** @brief Last observed viewport height in pixels. */
        unsigned Height{};
        /** @brief Stop taking over lines if painting fails and report the original failure. */
        bool Failed{};

    public:
        /** @brief Zero preserves bilingual native matching. Explicit translation requires the game's HUD locale. */
        explicit OriginsCaptions(const std::filesystem::path& file, int hud = 0, int language = 0,
                                 std::optional<ArkhamCaptionStyle> presentation = std::nullopt,
                                 Edition game = Edition::Origins243683);
        /** @brief Detach the callback target after all hooks have been removed. */
        ~OriginsCaptions();
        /** @brief Apply a validated runtime style, repainting the current HUD cue before committing it. */
        void ChangeStyle(const ArkhamCaptionStyle& style);
        /** @brief Display a local example when the HUD is idle. Never replace active or unmatched dialogue. */
        bool Preview();
        /** @brief Return the original string unless this session can render the selected subtitle. */
        static const OriginsString* Select(const OriginsString* value, int channel) noexcept;
        /** @brief Draw the prepared panel over the game immediately before a D3D9 presentation. */
        static void Present(IDirect3DDevice9& device) noexcept;

    private:
        /** @brief Identify the submitting game without logging the player's dialogue. */
        const wchar_t* Tag() const noexcept { return Game == Edition::City3718300 ? L"city" : L"origins"; }
        /** @brief Pair source and destination phrases only inside the same unambiguous dialogue event. */
        void Index(const std::filesystem::path& file, const char* locale, const char* language);
        /** @brief Reject conflicting translations and retain only consensus speaker identities. */
        void AddLine(const std::wstring& key, const CaptionCue* cue);
        /** @brief Prepare the selected line using the viewport dimensions and the shared renderer. */
        void Paint(const CaptionCue& cue);
    };
}
