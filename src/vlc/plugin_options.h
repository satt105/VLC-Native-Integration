#pragma once

#include "plugin_info.h"

namespace vni
{
[[nodiscard]] bool PreferFrench();
}

namespace vni::options
{
struct Text
{
    const char* en;
    const char* fr;
};

// French when Windows is displayed in French, English otherwise.
[[nodiscard]] inline const char* Tr(const Text& text)
{
    return PreferFrench() ? text.fr : text.en;
}

inline constexpr Text kDescription{ "Windows native integration", "Intégration native à Windows" };
inline constexpr Text kHelp{
    "Windows media controls and taskbar progress for VLC. Version " PLUGIN_VERSION_STR ", by " PLUGIN_AUTHOR ".",
    "Contrôles multimédias de Windows et progression dans la barre des tâches pour VLC. Version " PLUGIN_VERSION_STR
    ", par " PLUGIN_AUTHOR "." };

inline constexpr Text kSectionIntegrations{ "Integrations", "Intégrations" };
inline constexpr Text kSectionMediaControls{ "Media controls", "Contrôles multimédias" };

inline constexpr char kMediaControls[] = PLUGIN_SHORTNAME "-media-controls";
inline constexpr Text kMediaControlsText{ "Windows media controls", "Contrôles multimédias de Windows" };
inline constexpr Text kMediaControlsLong{
    "Show the playing track in the Windows media flyout and lock screen, and obey the media keys and headset buttons.",
    "Affiche le morceau en cours dans le panneau multimédia de Windows et sur l'écran de verrouillage, et obéit aux "
    "touches multimédias et aux boutons des casques." };

inline constexpr char kTaskbarProgress[] = PLUGIN_SHORTNAME "-taskbar-progress";
inline constexpr Text kTaskbarProgressText{ "Playback progress on the taskbar", "Progression dans la barre des tâches" };
inline constexpr Text kTaskbarProgressLong{
    "Fill VLC's taskbar button with the playback progress: green while playing, yellow while paused.",
    "Remplit le bouton de VLC dans la barre des tâches avec la progression : vert en lecture, jaune en pause." };

inline constexpr char kDefaultArtwork[] = PLUGIN_SHORTNAME "-default-artwork";
inline constexpr Text kDefaultArtworkText{ "VLC icon when there is no cover", "Icône de VLC sans pochette" };
inline constexpr Text kDefaultArtworkLong{
    "Show VLC's icon in the media flyout for tracks without cover art.",
    "Affiche l'icône de VLC dans le panneau multimédia pour les morceaux sans pochette." };

inline constexpr char kSkipStep[] = PLUGIN_SHORTNAME "-skip-step";
inline constexpr Text kSkipStepText{ "Fast forward / rewind step (seconds)", "Pas d'avance et de retour rapides (secondes)" };
inline constexpr Text kSkipStepLong{
    "How far the fast forward and rewind media buttons jump. 0 uses VLC's \"very short jump\" length.",
    "Durée du saut des boutons d'avance et de retour rapides. 0 reprend le « saut très court » de VLC." };
inline constexpr long long kSkipStepMax = 600;
}
