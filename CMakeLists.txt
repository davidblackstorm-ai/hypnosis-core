cmake_minimum_required(VERSION 3.22)

# HYPNOSIS CORE - VOLT MACHYNE
#   Windows : VST3 + Standalone (Visual Studio 2022, x64)
#   macOS   : VST3 + AU + Standalone, universale Intel + Apple Silicon (Xcode)
set(PLUGIN_NAME     "HypnosisCore")
set(PLUGIN_DISPLAY  "HYPNOSIS CORE")
set(PLUGIN_CODE     "Hypc")          # 4 caratteri, unico fra i plugin VOLT MACHYNE
set(PLUGIN_VERSION  "1.0.0")

# Queste due righe devono stare prima di project(). JUCE 9.0.1 accetta da macOS 10.11, ma gli
# Xcode attuali non scendono sotto 10.13: e' il minimo realistico.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Versione minima di macOS")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architetture macOS")

project(${PLUGIN_NAME} VERSION ${PLUGIN_VERSION} LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # nessun redistributable da installare

# JUCE locale: nessuno scaricamento automatico. Altro percorso: -DJUCE_LOCAL_DIR=...
set(JUCE_LOCAL_DIR "C:/JUCE" CACHE PATH "Cartella di JUCE (provato con 9.0.1 e 8.0.17)")
if(NOT EXISTS "${JUCE_LOCAL_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE non trovato in '${JUCE_LOCAL_DIR}'. Indicare il percorso con -DJUCE_LOCAL_DIR=<cartella>.")
endif()
add_subdirectory("${JUCE_LOCAL_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

# Regole di compilazione del codice nostro: avvisi al massimo e trattati come errori.
# Niente AVX obbligatorio: su x64 si resta sulle istruzioni di base (SSE2).
add_library(hypnosis_regole INTERFACE)
target_link_libraries(hypnosis_regole INTERFACE juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
if(MSVC)
    target_compile_options(hypnosis_regole INTERFACE /WX /utf-8)
else()
    # -ffp-contract=off: stessi arrotondamenti, quindi stesso suono, su Intel, AMD e Apple Silicon.
    # -Werror vale solo per i sorgenti nostri (piu' sotto): un avviso nuovo dentro JUCE non deve fermare tutto.
    target_compile_options(hypnosis_regole INTERFACE -ffp-contract=off)
endif()

# --- risorse e sorgenti comuni al plugin e alle prove ---------------------------------------------------
juce_add_binary_data(HypnosisCore_Risorse SOURCES Assets/font/RobotoCondensed-Regular.ttf Assets/font/RobotoCondensed-Bold.ttf)
set(HYPNOSIS_SORGENTI Source/PluginProcessor.cpp Source/PresetManager.cpp Source/PluginEditor.cpp
    Source/Tema.cpp Source/Controlli.cpp Source/Viste.cpp Source/MenuPreset.cpp Source/Tastiera.cpp)
if(NOT MSVC)
    set_source_files_properties(${HYPNOSIS_SORGENTI} Tests/DspTests.cpp Tests/PluginTests.cpp Tests/GraficaTests.cpp
        PROPERTIES COMPILE_OPTIONS -Werror)
endif()

# --- plugin --------------------------------------------------------------------------------------
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginProcessor.cpp" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Source/PluginEditor.cpp")
    if(APPLE)
        set(HYPNOSIS_FORMATI VST3 AU Standalone)
    else()
        set(HYPNOSIS_FORMATI VST3 Standalone)
    endif()
    juce_add_plugin(${PLUGIN_NAME}
        COMPANY_NAME             "VOLT MACHYNE"
        BUNDLE_ID                com.voltmachyne.hypnosiscore
        PLUGIN_MANUFACTURER_CODE Vltm
        PLUGIN_CODE              ${PLUGIN_CODE}
        PRODUCT_NAME             "${PLUGIN_DISPLAY}"
        FORMATS                  ${HYPNOSIS_FORMATI}
        VST3_CATEGORIES          Fx Modulation Distortion
        # Tipo 'aufx': Logic lo mostra fra i normali effetti audio, con il sidechain. Scelta accettata:
        # in Logic un 'aufx' non riceve note, quindi li' il comando MIDI non ha effetto. VST3 invariato.
        AU_MAIN_TYPE             kAudioUnitType_Effect
        IS_SYNTH                 FALSE
        IS_MIDI_EFFECT           FALSE
        NEEDS_MIDI_INPUT         TRUE
        NEEDS_MIDI_OUTPUT        FALSE
        # Solo macOS: senza questo testo lo Standalone non puo' chiedere l'ingresso audio.
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT    "HYPNOSIS CORE processes the sound of the audio input you choose."
        # Il manifesto automatico caricherebbe il plugin durante la compilazione, prima del controllo antivirus.
        VST3_AUTO_MANIFEST       FALSE
        COPY_PLUGIN_AFTER_BUILD  FALSE)
    target_sources(${PLUGIN_NAME} PRIVATE ${HYPNOSIS_SORGENTI})
    target_compile_definitions(${PLUGIN_NAME} PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0)      # servono solo le note: niente 2000 parametri finti
    target_link_libraries(${PLUGIN_NAME}
        PRIVATE juce::juce_audio_utils juce::juce_dsp HypnosisCore_Risorse hypnosis_regole
        PUBLIC  juce::juce_recommended_lto_flags)
else()
    message(STATUS "HYPNOSIS CORE: PluginProcessor.cpp e PluginEditor.cpp non ci sono ancora -> si costruiscono solo le prove DSP.")
endif()

# --- prove DSP ------------------------------------------------------------------------------------
option(HYPNOSIS_PROVE "Costruisce il programma di prova dei moduli DSP" ON)
if(HYPNOSIS_PROVE)
    juce_add_console_app(${PLUGIN_NAME}_DspTests PRODUCT_NAME "HypnosisCore_DspTests"
        COMPANY_NAME "VOLT MACHYNE" BUNDLE_ID com.voltmachyne.hypnosiscore.dsptests)
    target_sources(${PLUGIN_NAME}_DspTests PRIVATE Tests/DspTests.cpp)
    target_compile_definitions(${PLUGIN_NAME}_DspTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(${PLUGIN_NAME}_DspTests PRIVATE juce::juce_audio_basics hypnosis_regole)

    # Processore, preset e stato completi, senza host e senza finestre.
    juce_add_console_app(${PLUGIN_NAME}_PluginTests PRODUCT_NAME "HypnosisCore_PluginTests"
        COMPANY_NAME "VOLT MACHYNE" BUNDLE_ID com.voltmachyne.hypnosiscore.plugintests)
    target_sources(${PLUGIN_NAME}_PluginTests PRIVATE Tests/PluginTests.cpp ${HYPNOSIS_SORGENTI})
    target_compile_definitions(${PLUGIN_NAME}_PluginTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(${PLUGIN_NAME}_PluginTests PRIVATE juce::juce_audio_utils juce::juce_dsp HypnosisCore_Risorse hypnosis_regole)

    # Finestra completa, disegnata in memoria: sullo schermo non compare niente.
    juce_add_console_app(${PLUGIN_NAME}_GraficaTests PRODUCT_NAME "HypnosisCore_GraficaTests"
        COMPANY_NAME "VOLT MACHYNE" BUNDLE_ID com.voltmachyne.hypnosiscore.graficatests)
    target_sources(${PLUGIN_NAME}_GraficaTests PRIVATE Tests/GraficaTests.cpp ${HYPNOSIS_SORGENTI})
    target_compile_definitions(${PLUGIN_NAME}_GraficaTests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 HYPNOSIS_PROVE_GRAFICA=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(${PLUGIN_NAME}_GraficaTests PRIVATE juce::juce_audio_utils juce::juce_dsp HypnosisCore_Risorse hypnosis_regole)
endif()
