#define PLUG_NAME "EE-1176 mkii"
#define PLUG_MFR "EON Audio"
#define PLUG_VERSION_HEX 0x00010000
#define PLUG_VERSION_STR "1.0.0"
#define PLUG_UNIQUE_ID 'Ee11'
#define PLUG_MFR_ID 'EEFL'
#define PLUG_URL_STR ""
#define PLUG_EMAIL_STR ""
#define PLUG_COPYRIGHT_STR "Copyright 2026 EON Audio"
#define PLUG_CLASS_NAME Ee1176

#define BUNDLE_NAME "Ee1176"
#define BUNDLE_MFR "eeflabs"
#define BUNDLE_DOMAIN "com"

#define SHARED_RESOURCES_SUBPATH "Ee1176"

#define PLUG_CHANNEL_IO "1-1 2-2"

#define PLUG_LATENCY 0
#define PLUG_TYPE 0
#define PLUG_DOES_MIDI_IN 0
#define PLUG_DOES_MIDI_OUT 0
#define PLUG_DOES_MPE 0
#define PLUG_DOES_STATE_CHUNKS 0
#define PLUG_HAS_UI 1
#define PLUG_WIDTH 960
#define PLUG_HEIGHT 372
#define PLUG_FPS 60
#define PLUG_SHARED_RESOURCES 0
#define PLUG_HOST_RESIZE 0

#define AUV2_ENTRY Ee1176_Entry
#define AUV2_ENTRY_STR "Ee1176_Entry"
#define AUV2_FACTORY Ee1176_Factory
#define AUV2_VIEW_CLASS Ee1176_View
#define AUV2_VIEW_CLASS_STR "Ee1176_View"

#define AAX_TYPE_IDS 'EE11', 'EE12'
#define AAX_TYPE_IDS_AUDIOSUITE 'EEA1', 'EEA2'
#define AAX_PLUG_MFR_STR "EON Audio"
#define AAX_PLUG_NAME_STR "EE-1176 mkii\nEE11"
#define AAX_PLUG_CATEGORY_STR "Effect"
#define AAX_DOES_AUDIOSUITE 1

#define VST3_SUBCATEGORY "Fx"

#define CLAP_MANUAL_URL ""
#define CLAP_SUPPORT_URL "https://github.com/iPlug2/iPlug2/wiki"
#define CLAP_DESCRIPTION "FET-style limiting amplifier modelled on the 1176"
#define CLAP_FEATURES "audio-effect"//, "utility"

#define APP_NUM_CHANNELS 2
#define APP_N_VECTOR_WAIT 0
#define APP_MULT 1
#define APP_COPY_AUV3 0
#define APP_SIGNAL_VECTOR_SIZE 64

#define ROBOTO_FN "Roboto-Regular.ttf"
// Panel silkscreen faces — the 1176's legends are set in a condensed grotesque.
#define ROBOTO_CONDENSED_FN "RobotoCondensed-Regular.ttf"
#define ROBOTO_CONDENSED_BOLD_FN "RobotoCondensed-Bold.ttf"
// Baked faceplate (tools/render_design_preview.py bake-plugin). @2x files load by name.
#define PANEL_FN "ee-panel.png"
#define KEYS_ON_FN "ee-keys-on.png"
#define KEYS_HOVER_FN "ee-keys-hover.png"
#define METER_TOP_FN "ee-meter-top.png"
