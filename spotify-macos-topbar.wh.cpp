// ==WindhawkMod==
// @id              spotify-macos-topbar
// @name            Spotify macOS Top Bar
// @description     Barra flotante minimalista estilo macOS / Dynamic Island en el borde superior para controlar Spotify (reproducción y volumen interno vía Spotify Web API o Mezclador WASAPI).
// @version         1.2.3
// @author          Javier
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lgdiplus -ldwmapi -lole32 -loleaut32 -luuid -luser32 -lgdi32 -lwinhttp -lws2_32 -lbcrypt -lshell32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Spotify macOS Top Bar

Barra flotante minimalista estilo **macOS / Dynamic Island** situada en el borde
superior de la pantalla para controlar **Spotify** sin robar el foco de tus
aplicaciones o juegos.

## Modos de control de volumen
1. **Spotify Web API (`spotify_api`) — Volumen interno de Spotify (Premium):**
   - Mueve y sincroniza directamente el **deslizador interno de Spotify** (abajo
     a la derecha en la app), incluso si Spotify está minimizado o en la bandeja.
   - **Configuración rápida (1 sola vez, 100% gratis):**
     1. Entra en https://developer.spotify.com/dashboard con tu cuenta Premium.
     2. Pulsa **Create app** y añade esta *Redirect URI*:
        `http://127.0.0.1:8888/callback`
     3. Marca **Web API**, guarda y copia tu **Client ID**.
     4. Pega el **Client ID** en los ajustes del mod y selecciona el modo
        **Volumen interno de Spotify (Web API)**.
     5. Despliega la barra y haz clic en el indicador **Login** (o en el slider
        de volumen) para autorizar tu cuenta en el navegador. El token se guarda
        y se renueva automáticamente.
2. **Mezclador de Windows (`wasapi`):**
   - Controla exclusivamente la sesión de audio de `Spotify.exe` en Windows
     (`ISimpleAudioVolume`) sin tocar el volumen maestro ni necesitar cuenta Premium.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- volumeMode: spotify_api
  $name: Modo de control de volumen
  $description: Elige si controlar el deslizador interno de Spotify (Web API, requiere Client ID y Premium) o la sesión de audio de Windows (WASAPI).
  $options:
    - spotify_api: Volumen interno de Spotify (Web API)
    - wasapi: Mezclador de Windows (WASAPI)
- spotifyClientId: ""
  $name: Spotify Client ID (para Web API)
  $description: Client ID de tu app en developer.spotify.com/dashboard (Redirect URI = http://127.0.0.1:8888/callback). Si está vacío, se usará WASAPI automáticamente.
- horizontalPosition: right
  $name: Posición horizontal
  $description: Ubicación de la barra en el borde superior de la pantalla.
  $options:
    - left: Izquierda superior
    - center: Centro superior
    - right: Derecha superior
- marginX: 165
  $name: Margen horizontal (px)
  $description: Separación desde el borde izquierdo o derecho (165 px en 'right' deja libres los botones de cerrar/maximizar y las pestañas de Chrome).
- marginY: 10
  $name: Margen superior (px)
  $description: Distancia vertical desde el borde superior cuando la barra está desplegada.
- hotZoneHeight: 2
  $name: Altura de la zona sensible (px)
  $description: Grosor en píxeles de la zona invisible en el borde superior que activa la barra (2 px evita aperturas accidentales en pestañas de Chrome).
- volumeStep: 5
  $name: Paso de volumen (%)
  $description: Porcentaje que sube o baja al pulsar +/- o usar la rueda del ratón.
- theme: dark
  $name: Tema visual
  $description: Estilo visual tipo macOS para la barra flotante.
  $options:
    - dark: Oscuro (macOS Dark)
    - light: Claro (macOS Light)
- hideDelayMs: 400
  $name: Retardo de ocultación (ms)
  $description: Tiempo de espera antes de ocultar la barra al sacar el cursor.
- hideWhenSpotifyFocused: false
  $name: Ocultar si Spotify está en primer plano
  $description: Oculta el disparador cuando Spotify es la ventana activa (siempre se oculta si Spotify está en pantalla completa).
*/
// ==/WindhawkModSettings==

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <dwmapi.h>
#include <gdiplus.h>
#include <tlhelp32.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <endpointvolume.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <cwctype>
#include <mutex>
#include <string>
#include <vector>

// ============================================================================
// Constantes y GUIDs explícitos para compatibilidad total con Clang/MinGW
// ============================================================================

#ifndef DWMWA_TRANSITIONS_FORCEDISABLED
#define DWMWA_TRANSITIONS_FORCEDISABLED 3
#endif

#ifndef DWMWA_EXCLUDED_FROM_PEEK
#define DWMWA_EXCLUDED_FROM_PEEK 12
#endif

#ifndef APPCOMMAND_MEDIA_NEXTTRACK
#define APPCOMMAND_MEDIA_NEXTTRACK 11
#endif

#ifndef APPCOMMAND_MEDIA_PREVIOUSTRACK
#define APPCOMMAND_MEDIA_PREVIOUSTRACK 12
#endif

#ifndef APPCOMMAND_MEDIA_PLAY_PAUSE
#define APPCOMMAND_MEDIA_PLAY_PAUSE 14
#endif

static const CLSID kClsidMMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}
};
static const IID kIidIMMDeviceEnumerator = {
    0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}
};
static const IID kIidIAudioSessionManager2 = {
    0x77AA99A0, 0x1BD6, 0x484F, {0x8B, 0xC7, 0x2C, 0x65, 0x4C, 0x9A, 0x9B, 0x6F}
};
static const IID kIidIAudioSessionControl2 = {
    0xBFB7FF88, 0x7239, 0x4FC9, {0x8F, 0xA2, 0x07, 0xC9, 0x50, 0xBE, 0x9C, 0x6D}
};
static const IID kIidISimpleAudioVolume = {
    0x87CE5498, 0x68D6, 0x44E5, {0x92, 0x15, 0x6D, 0xA4, 0x7E, 0xF8, 0x83, 0xD8}
};

// Mensajes internos entre hilos
constexpr UINT WM_APP_EXIT            = WM_APP + 1;
constexpr UINT WM_APP_RELOAD_SETTINGS = WM_APP + 2;
constexpr UINT WM_APP_API_UPDATED     = WM_APP + 3;

// Temporizadores Win32
constexpr UINT_PTR IDT_CHECK_SPOTIFY = 1001;
constexpr UINT_PTR IDT_POLL_MOUSE    = 1002;
constexpr UINT_PTR IDT_ANIMATION     = 1003;
constexpr UINT_PTR IDT_HIDE_DELAY    = 1004;

// Geometría base y expandida de la píldora (efecto Dynamic Island)
constexpr int kShadowPad      = 12;
constexpr int kBasePillWidth  = 348;  // Ancho compacto (sin carátula)
constexpr int kArtExtraWidth  = 24;   // Expansión horizontal al mostrar la carátula
constexpr int kPillWidth      = kBasePillWidth + kArtExtraWidth;  // Ancho máximo (372 px)
constexpr int kPillHeight     = 44;
constexpr int kWndWidth       = kPillWidth + kShadowPad * 2;
constexpr int kWndHeight      = kPillHeight + kShadowPad * 2;

static const wchar_t* kWindowClassName = L"WindhawkSpotifyMacOSTopBarWnd";
static const wchar_t* kMutexName       = L"Local\\WindhawkSpotifyMacOSTopBar_SingleInstance";
static const char*    kRedirectUri     = "http://127.0.0.1:8888/callback";
constexpr int         kCallbackPort    = 8888;

// ============================================================================
// Utilidades auxiliares
// ============================================================================

template <typename T>
static T ClampVal(T value, T minVal, T maxVal) {
    if (value < minVal) return minVal;
    if (value > maxVal) return maxVal;
    return value;
}

template <typename T>
class ComPtr {
public:
    ComPtr() : ptr_(nullptr) {}
    ~ComPtr() { Reset(); }

    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    T* Get() const { return ptr_; }
    T** Put() {
        Reset();
        return &ptr_;
    }
    T* operator->() const { return ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }

    void Reset() {
        if (ptr_) {
            ptr_->Release();
            ptr_ = nullptr;
        }
    }

private:
    T* ptr_;
};

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                                  nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()),
                        &out[0], len, nullptr, nullptr);
    return out;
}

static std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], len);
    return out;
}

static std::string TrimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

static std::string UrlEncode(const std::string& s) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(s.size() * 3);
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0xF]);
            out.push_back(kHex[c & 0xF]);
        }
    }
    return out;
}

// ============================================================================
// Configuración del mod
// ============================================================================

enum class VolumeMode {
    SpotifyApi,
    Wasapi
};

enum class HorizontalPos {
    Left,
    Center,
    Right
};

enum class ThemeMode {
    Dark,
    Light
};

struct ModSettings {
    VolumeMode volumeMode = VolumeMode::SpotifyApi;
    std::string spotifyClientId;
    HorizontalPos horizontalPos = HorizontalPos::Right;
    int marginX = 165;
    int marginY = 10;
    int hotZoneHeight = 2;
    int volumeStep = 5;
    ThemeMode theme = ThemeMode::Dark;
    int hideDelayMs = 400;
    bool hideWhenSpotifyFocused = false;
};

static std::mutex g_settingsMutex;
static ModSettings g_settings;

static void LoadSettings() {
    ModSettings loaded;

    PCWSTR modeStr = Wh_GetStringSetting(L"volumeMode");
    if (modeStr) {
        if (_wcsicmp(modeStr, L"wasapi") == 0) {
            loaded.volumeMode = VolumeMode::Wasapi;
        } else {
            loaded.volumeMode = VolumeMode::SpotifyApi;
        }
        Wh_FreeStringSetting(modeStr);
    }

    PCWSTR cidStr = Wh_GetStringSetting(L"spotifyClientId");
    if (cidStr) {
        loaded.spotifyClientId = TrimAscii(WideToUtf8(cidStr));
        Wh_FreeStringSetting(cidStr);
    }

    PCWSTR posStr = Wh_GetStringSetting(L"horizontalPosition");
    if (posStr) {
        if (_wcsicmp(posStr, L"left") == 0) {
            loaded.horizontalPos = HorizontalPos::Left;
        } else if (_wcsicmp(posStr, L"right") == 0) {
            loaded.horizontalPos = HorizontalPos::Right;
        } else {
            loaded.horizontalPos = HorizontalPos::Center;
        }
        Wh_FreeStringSetting(posStr);
    }

    PCWSTR themeStr = Wh_GetStringSetting(L"theme");
    if (themeStr) {
        if (_wcsicmp(themeStr, L"light") == 0) {
            loaded.theme = ThemeMode::Light;
        } else {
            loaded.theme = ThemeMode::Dark;
        }
        Wh_FreeStringSetting(themeStr);
    }

    loaded.marginX       = ClampVal(Wh_GetIntSetting(L"marginX"), 0, 600);
    loaded.marginY       = ClampVal(Wh_GetIntSetting(L"marginY"), 0, 120);
    loaded.hotZoneHeight = ClampVal(Wh_GetIntSetting(L"hotZoneHeight"), 1, 40);
    loaded.volumeStep    = ClampVal(Wh_GetIntSetting(L"volumeStep"), 1, 25);
    loaded.hideDelayMs   = ClampVal(Wh_GetIntSetting(L"hideDelayMs"), 100, 3000);
    loaded.hideWhenSpotifyFocused = (Wh_GetIntSetting(L"hideWhenSpotifyFocused") != 0);

    std::lock_guard<std::mutex> lock(g_settingsMutex);
    g_settings = loaded;
}

static ModSettings GetSettingsSnapshot() {
    std::lock_guard<std::mutex> lock(g_settingsMutex);
    return g_settings;
}

static bool ShouldUseSpotifyApi(const ModSettings& s) {
    return (s.volumeMode == VolumeMode::SpotifyApi) && !s.spotifyClientId.empty();
}

// ============================================================================
// Cliente Spotify Web API (OAuth 2.0 PKCE + WinHTTP + Sincronización en hilo)
// ============================================================================

static std::atomic<HWND> g_hwnd{nullptr};
static std::atomic<bool> g_shuttingDown{false};

// Generación aleatoria criptográfica (CNG BCrypt) alfanumérica segura para PKCE y state
static std::string GenerateRandomString(size_t length) {
    static const char kCharset[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    constexpr size_t kCharsetLen = sizeof(kCharset) - 1;

    std::vector<unsigned char> buf(length);
    if (BCryptGenRandom(nullptr, buf.data(), static_cast<ULONG>(buf.size()),
                        BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        for (size_t i = 0; i < length; ++i) {
            buf[i] = static_cast<unsigned char>(rand() & 0xFF);
        }
    }

    std::string out;
    out.reserve(length);
    for (unsigned char b : buf) {
        out.push_back(kCharset[b % kCharsetLen]);
    }
    return out;
}

static std::string Base64UrlEncode(const unsigned char* data, size_t len) {
    static const char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);

    size_t i = 0;
    while (i + 2 < len) {
        unsigned int n = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
        out.push_back(kTable[(n >> 18) & 63]);
        out.push_back(kTable[(n >> 12) & 63]);
        out.push_back(kTable[(n >> 6) & 63]);
        out.push_back(kTable[n & 63]);
        i += 3;
    }
    if (i < len) {
        unsigned int n = data[i] << 16;
        if (i + 1 < len) n |= data[i + 1] << 8;
        out.push_back(kTable[(n >> 18) & 63]);
        out.push_back(kTable[(n >> 12) & 63]);
        if (i + 1 < len) {
            out.push_back(kTable[(n >> 6) & 63]);
        }
    }
    return out;
}

static std::string ComputePkceChallenge(const std::string& verifier) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    unsigned char digest[32] = {};
    bool ok = false;

    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
        if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) == 0) {
            if (BCryptHashData(hHash,
                               reinterpret_cast<PUCHAR>(const_cast<char*>(verifier.data())),
                               static_cast<ULONG>(verifier.size()), 0) == 0 &&
                BCryptFinishHash(hHash, digest, sizeof(digest), 0) == 0) {
                ok = true;
            }
            BCryptDestroyHash(hHash);
        }
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }

    return ok ? Base64UrlEncode(digest, sizeof(digest)) : std::string();
}

// Extractores JSON ligeros sin dependencias externas
static bool JsonGetString(const std::string& json, const char* key, std::string& out) {
    std::string pattern = std::string("\"") + key + "\"";
    size_t pos = json.find(pattern);
    if (pos == std::string::npos) return false;

    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return false;
    ++pos;

    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;

    std::string val;
    while (pos < json.size()) {
        char c = json[pos++];
        if (c == '\\' && pos < json.size()) {
            val.push_back(json[pos++]);
        } else if (c == '"') {
            out = val;
            return true;
        } else {
            val.push_back(c);
        }
    }
    return false;
}

static bool JsonGetInt(const std::string& json, const char* key, int& out) {
    std::string pattern = std::string("\"") + key + "\"";
    size_t pos = json.find(pattern);
    if (pos == std::string::npos) return false;

    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return false;
    ++pos;

    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) {
        ++pos;
    }
    if (pos >= json.size() || (json[pos] != '-' && (json[pos] < '0' || json[pos] > '9'))) {
        return false;
    }

    out = std::atoi(json.c_str() + pos);
    return true;
}

static bool JsonGetBool(const std::string& json, const char* key, bool& out) {
    std::string pattern = std::string("\"") + key + "\"";
    size_t pos = json.find(pattern);
    if (pos == std::string::npos) return false;

    pos = json.find(':', pos + pattern.size());
    if (pos == std::string::npos) return false;
    ++pos;

    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\r' || json[pos] == '\n')) {
        ++pos;
    }
    if (json.compare(pos, 4, "true") == 0) {
        out = true;
        return true;
    }
    if (json.compare(pos, 5, "false") == 0) {
        out = false;
        return true;
    }
    return false;
}

// Petición HTTPS genérica con WinHTTP
struct HttpResponse {
    DWORD statusCode = 0;
    std::string body;
};

static HttpResponse WinHttpRequest(const wchar_t* host,
                                   const wchar_t* method,
                                   const wchar_t* path,
                                   const std::wstring& extraHeaders,
                                   const std::string& body) {
    HttpResponse resp;

    HINTERNET hSession = WinHttpOpen(
        L"WindhawkSpotifyTopBar/1.1",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSession) return resp;

    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 5000);

    HINTERNET hConnect = WinHttpConnect(hSession, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (hConnect) {
        HINTERNET hRequest = WinHttpOpenRequest(
            hConnect, method, path, nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE
        );
        if (hRequest) {
            BOOL sent = WinHttpSendRequest(
                hRequest,
                extraHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extraHeaders.c_str(),
                extraHeaders.empty() ? 0 : static_cast<DWORD>(extraHeaders.size()),
                body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(body.data()),
                static_cast<DWORD>(body.size()),
                static_cast<DWORD>(body.size()),
                0
            );
            if (sent && WinHttpReceiveResponse(hRequest, nullptr)) {
                DWORD statusSize = sizeof(resp.statusCode);
                WinHttpQueryHeaders(
                    hRequest,
                    WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                    WINHTTP_HEADER_NAME_BY_INDEX,
                    &resp.statusCode,
                    &statusSize,
                    WINHTTP_NO_HEADER_INDEX
                );

                DWORD avail = 0;
                while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                    std::vector<char> chunk(avail);
                    DWORD read = 0;
                    if (WinHttpReadData(hRequest, chunk.data(), avail, &read) && read > 0) {
                        resp.body.append(chunk.data(), read);
                    } else {
                        break;
                    }
                }
            }
            WinHttpCloseHandle(hRequest);
        }
        WinHttpCloseHandle(hConnect);
    }

    WinHttpCloseHandle(hSession);
    return resp;
}

// Almacenamiento local del token OAuth en %LOCALAPPDATA%\WindhawkSpotifyTopBar\tokens.ini
static std::wstring GetTokenFilePath() {
    wchar_t localAppData[MAX_PATH] = {};
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L"";

    std::wstring dir = std::wstring(localAppData) + L"\\WindhawkSpotifyTopBar";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\tokens.ini";
}

struct SpotifyApiState {
    std::mutex mtx;
    std::string clientId;
    std::string accessToken;
    std::string refreshToken;
    long long expiresAt = 0;  // Unix timestamp (segundos)

    // Estado sincronizado del reproductor de Spotify
    bool authorized = false;
    bool authInProgress = false;
    bool hasVolumeData = false;
    int volumePercent = 100;
    int preMuteVolume = 50;
    bool isMuted = false;
    bool isPlaying = false;

    // Carátula de la canción actual (descargada en segundo plano)
    std::string coverUrl;
    std::vector<unsigned char> coverBytes;
    uint32_t coverVersion = 0;

    // Control de escritura con debounce y polling
    bool pendingVolumeWrite = false;
    int pendingVolumePercent = 100;
    ULONGLONG lastVolumeRequestTick = 0;
    ULONGLONG lastVolumeSentTick = 0;
    bool forcePollNow = false;
    ULONGLONG forcePollAtTick = 0;
};

static SpotifyApiState g_api;
static std::atomic<bool> g_barVisibleFlag{false};
static HANDLE g_apiThread = nullptr;

static void SaveTokensLocked() {
    std::wstring path = GetTokenFilePath();
    if (path.empty()) return;

    WritePrivateProfileStringW(L"OAuth", L"ClientId", Utf8ToWide(g_api.clientId).c_str(), path.c_str());
    WritePrivateProfileStringW(L"OAuth", L"AccessToken", Utf8ToWide(g_api.accessToken).c_str(), path.c_str());
    WritePrivateProfileStringW(L"OAuth", L"RefreshToken", Utf8ToWide(g_api.refreshToken).c_str(), path.c_str());

    wchar_t expBuf[32] = {};
    std::swprintf(expBuf, 32, L"%lld", g_api.expiresAt);
    WritePrivateProfileStringW(L"OAuth", L"ExpiresAt", expBuf, path.c_str());
}

static void LoadTokensForClientId(const std::string& clientId) {
    std::lock_guard<std::mutex> lock(g_api.mtx);
    g_api.clientId = clientId;
    g_api.accessToken.clear();
    g_api.refreshToken.clear();
    g_api.expiresAt = 0;
    g_api.authorized = false;
    g_api.hasVolumeData = false;

    if (clientId.empty()) return;

    std::wstring path = GetTokenFilePath();
    if (path.empty()) return;

    wchar_t savedCid[128] = {};
    wchar_t savedAccess[1024] = {};
    wchar_t savedRefresh[1024] = {};
    wchar_t savedExp[64] = {};

    GetPrivateProfileStringW(L"OAuth", L"ClientId", L"", savedCid, 128, path.c_str());
    if (WideToUtf8(savedCid) != clientId) {
        return;  // El Client ID cambió; se requiere nueva autorización
    }

    GetPrivateProfileStringW(L"OAuth", L"AccessToken", L"", savedAccess, 1024, path.c_str());
    GetPrivateProfileStringW(L"OAuth", L"RefreshToken", L"", savedRefresh, 1024, path.c_str());
    GetPrivateProfileStringW(L"OAuth", L"ExpiresAt", L"0", savedExp, 64, path.c_str());

    g_api.accessToken  = WideToUtf8(savedAccess);
    g_api.refreshToken = WideToUtf8(savedRefresh);
    g_api.expiresAt    = _wtoi64(savedExp);
    g_api.authorized   = !g_api.refreshToken.empty();
    g_api.forcePollNow = g_api.authorized;
}

static bool RefreshSpotifyAccessToken() {
    std::string clientId, refreshToken;
    {
        std::lock_guard<std::mutex> lock(g_api.mtx);
        clientId = g_api.clientId;
        refreshToken = g_api.refreshToken;
    }
    if (clientId.empty() || refreshToken.empty()) return false;

    std::string form =
        "grant_type=refresh_token"
        "&refresh_token=" + UrlEncode(refreshToken) +
        "&client_id=" + UrlEncode(clientId);

    HttpResponse resp = WinHttpRequest(
        L"accounts.spotify.com",
        L"POST",
        L"/api/token",
        L"Content-Type: application/x-www-form-urlencoded\r\n",
        form
    );

    if (resp.statusCode != 200) {
        // Si el refresh token caducó (6 meses) o fue revocado, marcar como no autorizado
        if (resp.statusCode == 400 || resp.statusCode == 401) {
            std::lock_guard<std::mutex> lock(g_api.mtx);
            g_api.authorized = false;
            g_api.accessToken.clear();
            g_api.refreshToken.clear();
            SaveTokensLocked();
            HWND hwnd = g_hwnd.load();
            if (hwnd) PostMessageW(hwnd, WM_APP_API_UPDATED, 0, 0);
        }
        return false;
    }

    std::string newAccess, newRefresh;
    int expiresIn = 3600;
    if (!JsonGetString(resp.body, "access_token", newAccess)) {
        return false;
    }
    JsonGetString(resp.body, "refresh_token", newRefresh);
    JsonGetInt(resp.body, "expires_in", expiresIn);

    {
        std::lock_guard<std::mutex> lock(g_api.mtx);
        g_api.accessToken = newAccess;
        if (!newRefresh.empty()) {
            g_api.refreshToken = newRefresh;
        }
        g_api.expiresAt = static_cast<long long>(std::time(nullptr)) + expiresIn - 60;
        g_api.authorized = true;
        SaveTokensLocked();
    }

    return true;
}

static bool EnsureValidAccessToken(std::string& outToken) {
    bool needsRefresh = false;
    {
        std::lock_guard<std::mutex> lock(g_api.mtx);
        if (!g_api.authorized || g_api.refreshToken.empty()) return false;
        long long now = static_cast<long long>(std::time(nullptr));
        if (g_api.accessToken.empty() || now >= g_api.expiresAt) {
            needsRefresh = true;
        } else {
            outToken = g_api.accessToken;
            return true;
        }
    }

    if (needsRefresh && RefreshSpotifyAccessToken()) {
        std::lock_guard<std::mutex> lock(g_api.mtx);
        outToken = g_api.accessToken;
        return !outToken.empty();
    }
    return false;
}

// Extrae la URL de la carátula (preferiblemente 300x300) desde la respuesta JSON de /v1/me/player.
static std::string ExtractCoverUrlFromPlayerJson(const std::string& json) {
    size_t itemPos = json.find("\"item\"");
    if (itemPos == std::string::npos) return {};

    size_t imagesPos = json.find("\"images\"", itemPos);
    if (imagesPos == std::string::npos) return {};

    size_t arrStart = json.find('[', imagesPos);
    if (arrStart == std::string::npos) return {};
    size_t arrEnd = json.find(']', arrStart);
    if (arrEnd == std::string::npos) return {};

    std::string arrSlice = json.substr(arrStart, arrEnd - arrStart + 1);
    std::vector<std::string> urls;
    size_t searchPos = 0;

    while (true) {
        size_t urlKey = arrSlice.find("\"url\"", searchPos);
        if (urlKey == std::string::npos) break;

        size_t colon = arrSlice.find(':', urlKey + 5);
        if (colon == std::string::npos) break;
        size_t q1 = arrSlice.find('"', colon + 1);
        if (q1 == std::string::npos) break;
        size_t q2 = arrSlice.find('"', q1 + 1);
        if (q2 == std::string::npos) break;

        std::string url = arrSlice.substr(q1 + 1, q2 - q1 - 1);
        if (url.rfind("https://", 0) == 0) {
            urls.push_back(url);
        }
        searchPos = q2 + 1;
    }

    if (urls.empty()) return {};
    // Spotify devuelve [640x640, 300x300, 64x64]; 300x300 es ligero y muy nítido
    return (urls.size() >= 2) ? urls[1] : urls[0];
}

// Descarga una imagen HTTPS (por ejemplo https://i.scdn.co/image/...) en memoria.
static bool DownloadHttpsBytes(const std::string& httpsUrl, std::vector<unsigned char>& outBytes) {
    const std::string prefix = "https://";
    if (httpsUrl.rfind(prefix, 0) != 0) return false;

    size_t hostStart = prefix.size();
    size_t pathStart = httpsUrl.find('/', hostStart);
    if (pathStart == std::string::npos) return false;

    std::wstring host = Utf8ToWide(httpsUrl.substr(hostStart, pathStart - hostStart));
    std::wstring path = Utf8ToWide(httpsUrl.substr(pathStart));

    HttpResponse resp = WinHttpRequest(host.c_str(), L"GET", path.c_str(), L"", "");
    if (resp.statusCode != 200 || resp.body.empty()) return false;

    outBytes.assign(resp.body.begin(), resp.body.end());
    return true;
}

static void SpotifyApiPollPlayer() {
    std::string token;
    if (!EnsureValidAccessToken(token)) return;

    std::wstring authHeader = L"Authorization: Bearer " + Utf8ToWide(token) + L"\r\n";
    HttpResponse resp = WinHttpRequest(L"api.spotify.com", L"GET", L"/v1/me/player", authHeader, "");

    if (resp.statusCode == 401 && RefreshSpotifyAccessToken()) {
        if (EnsureValidAccessToken(token)) {
            authHeader = L"Authorization: Bearer " + Utf8ToWide(token) + L"\r\n";
            resp = WinHttpRequest(L"api.spotify.com", L"GET", L"/v1/me/player", authHeader, "");
        }
    }

    if (resp.statusCode == 204) {
        // Sin reproducción activa
        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(g_api.mtx);
            if (g_api.isPlaying) {
                g_api.isPlaying = false;
                changed = true;
            }
        }
        if (changed) {
            HWND hwnd = g_hwnd.load();
            if (hwnd) PostMessageW(hwnd, WM_APP_API_UPDATED, 0, 0);
        }
        return;
    }

    if (resp.statusCode == 200) {
        int volPct = -1;
        bool playing = false;
        bool hasVol = JsonGetInt(resp.body, "volume_percent", volPct);
        bool hasPlay = JsonGetBool(resp.body, "is_playing", playing);
        std::string newCoverUrl = ExtractCoverUrlFromPlayerJson(resp.body);

        // Si cambió la carátula, descargarla fuera del lock
        bool needDownloadCover = false;
        {
            std::lock_guard<std::mutex> lock(g_api.mtx);
            if (!newCoverUrl.empty() && newCoverUrl != g_api.coverUrl) {
                needDownloadCover = true;
            }
        }

        std::vector<unsigned char> downloadedCover;
        bool coverDownloaded = false;
        if (needDownloadCover) {
            coverDownloaded = DownloadHttpsBytes(newCoverUrl, downloadedCover);
        }

        bool changed = false;
        {
            std::lock_guard<std::mutex> lock(g_api.mtx);
            if (!g_api.pendingVolumeWrite) {
                if (hasVol) {
                    volPct = ClampVal(volPct, 0, 100);
                    if (!g_api.hasVolumeData || g_api.volumePercent != volPct) {
                        g_api.volumePercent = volPct;
                        g_api.isMuted = (volPct == 0);
                        if (volPct > 0) g_api.preMuteVolume = volPct;
                        g_api.hasVolumeData = true;
                        changed = true;
                    }
                }
                if (hasPlay && g_api.isPlaying != playing) {
                    g_api.isPlaying = playing;
                    changed = true;
                }
            }
            if (coverDownloaded) {
                g_api.coverUrl = newCoverUrl;
                g_api.coverBytes = std::move(downloadedCover);
                ++g_api.coverVersion;
                changed = true;
            }
        }

        if (changed) {
            HWND hwnd = g_hwnd.load();
            if (hwnd) PostMessageW(hwnd, WM_APP_API_UPDATED, 0, 0);
        }
    }
}

static void SpotifyApiSetVolume(int volumePercent) {
    std::string token;
    if (!EnsureValidAccessToken(token)) return;

    volumePercent = ClampVal(volumePercent, 0, 100);
    wchar_t path[128] = {};
    std::swprintf(path, 128, L"/v1/me/player/volume?volume_percent=%d", volumePercent);

    std::wstring authHeader = L"Authorization: Bearer " + Utf8ToWide(token) + L"\r\n";
    HttpResponse resp = WinHttpRequest(L"api.spotify.com", L"PUT", path, authHeader, "");

    if (resp.statusCode == 401 && RefreshSpotifyAccessToken()) {
        if (EnsureValidAccessToken(token)) {
            authHeader = L"Authorization: Bearer " + Utf8ToWide(token) + L"\r\n";
            WinHttpRequest(L"api.spotify.com", L"PUT", path, authHeader, "");
        }
    }
}

static void QueueSpotifyApiVolume(int volumePercent) {
    std::lock_guard<std::mutex> lock(g_api.mtx);
    volumePercent = ClampVal(volumePercent, 0, 100);
    g_api.volumePercent = volumePercent;
    g_api.isMuted = (volumePercent == 0);
    if (volumePercent > 0) g_api.preMuteVolume = volumePercent;
    g_api.hasVolumeData = true;
    g_api.pendingVolumeWrite = true;
    g_api.pendingVolumePercent = volumePercent;
    g_api.lastVolumeRequestTick = GetTickCount64();
}

// Hilo puntual de autorización OAuth PKCE mediante servidor local 127.0.0.1:8888
static DWORD WINAPI OAuthLoginThreadProc(LPVOID) {
    std::string clientId;
    {
        std::lock_guard<std::mutex> lock(g_api.mtx);
        if (g_api.authInProgress || g_api.clientId.empty()) return 0;
        g_api.authInProgress = true;
        clientId = g_api.clientId;
    }

    HWND notifyHwnd = g_hwnd.load();
    if (notifyHwnd) PostMessageW(notifyHwnd, WM_APP_API_UPDATED, 0, 0);

    std::string verifier  = GenerateRandomString(64);
    std::string challenge = ComputePkceChallenge(verifier);
    std::string state     = GenerateRandomString(24);

    WSADATA wsa = {};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
        SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listenSock != INVALID_SOCKET) {
            int opt = 1;
            setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

            sockaddr_in addr = {};
            addr.sin_family = AF_INET;
            addr.sin_port = htons(kCallbackPort);
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

            if (bind(listenSock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 &&
                listen(listenSock, 1) == 0) {

                // Abrir el navegador predeterminado con la pantalla oficial de autorización de Spotify
                std::string authUrl =
                    "https://accounts.spotify.com/authorize"
                    "?response_type=code"
                    "&client_id=" + UrlEncode(clientId) +
                    "&scope=" + UrlEncode("user-read-playback-state user-modify-playback-state") +
                    "&redirect_uri=" + UrlEncode(kRedirectUri) +
                    "&state=" + UrlEncode(state) +
                    "&code_challenge_method=S256"
                    "&code_challenge=" + UrlEncode(challenge);

                ShellExecuteW(nullptr, L"open", Utf8ToWide(authUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);

                // Esperar hasta 120 segundos a que el usuario acepte en el navegador
                ULONGLONG startTick = GetTickCount64();
                while (!g_shuttingDown.load() && (GetTickCount64() - startTick) < 120000) {
                    fd_set readSet;
                    FD_ZERO(&readSet);
                    FD_SET(listenSock, &readSet);
                    timeval tv = {1, 0};

                    int sel = select(0, &readSet, nullptr, nullptr, &tv);
                    if (sel > 0 && FD_ISSET(listenSock, &readSet)) {
                        SOCKET clientSock = accept(listenSock, nullptr, nullptr);
                        if (clientSock != INVALID_SOCKET) {
                            char reqBuf[8192] = {};
                            int recvd = recv(clientSock, reqBuf, sizeof(reqBuf) - 1, 0);
                            if (recvd > 0) {
                                std::string req(reqBuf, recvd);
                                size_t lineEnd = req.find("\r\n");
                                std::string firstLine = (lineEnd != std::string::npos) ? req.substr(0, lineEnd) : req;

                                // Ignorar peticiones secundarias del navegador (p. ej. /favicon.ico)
                                if (firstLine.find("/callback") == std::string::npos) {
                                    const char* notFound =
                                        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                                    send(clientSock, notFound, static_cast<int>(std::strlen(notFound)), 0);
                                    closesocket(clientSock);
                                    continue;
                                }

                                std::string authCode;
                                bool stateOk = (firstLine.find("state=" + state) != std::string::npos);
                                size_t codePos = firstLine.find("code=");
                                if (stateOk && codePos != std::string::npos) {
                                    codePos += 5;
                                    size_t codeEnd = firstLine.find_first_of("& \r\n", codePos);
                                    if (codeEnd == std::string::npos) codeEnd = firstLine.size();
                                    authCode = firstLine.substr(codePos, codeEnd - codePos);
                                }

                                bool tokenOk = false;
                                DWORD tokenStatus = 0;
                                if (!authCode.empty()) {
                                    std::string form =
                                        "grant_type=authorization_code"
                                        "&code=" + UrlEncode(authCode) +
                                        "&redirect_uri=" + UrlEncode(kRedirectUri) +
                                        "&client_id=" + UrlEncode(clientId) +
                                        "&code_verifier=" + UrlEncode(verifier);

                                    HttpResponse resp = WinHttpRequest(
                                        L"accounts.spotify.com",
                                        L"POST",
                                        L"/api/token",
                                        L"Content-Type: application/x-www-form-urlencoded\r\n",
                                        form
                                    );
                                    tokenStatus = resp.statusCode;

                                    if (resp.statusCode == 200) {
                                        std::string newAccess, newRefresh;
                                        int expiresIn = 3600;
                                        if (JsonGetString(resp.body, "access_token", newAccess) &&
                                            JsonGetString(resp.body, "refresh_token", newRefresh)) {
                                            JsonGetInt(resp.body, "expires_in", expiresIn);
                                            std::lock_guard<std::mutex> lock(g_api.mtx);
                                            g_api.accessToken = newAccess;
                                            g_api.refreshToken = newRefresh;
                                            g_api.expiresAt = static_cast<long long>(std::time(nullptr)) + expiresIn - 60;
                                            g_api.authorized = true;
                                            g_api.forcePollNow = true;
                                            SaveTokensLocked();
                                            tokenOk = true;
                                        }
                                    }
                                }

                                std::string htmlResp;
                                if (tokenOk) {
                                    htmlResp =
                                        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
                                        "<html><body style='font-family:Segoe UI,sans-serif;background:#121212;color:#fff;text-align:center;padding:60px;'>"
                                        "<h2 style='color:#1DB954;'>Spotify Top Bar conectado</h2>"
                                        "<p>Ya puedes cerrar esta pestana y controlar el volumen interno de Spotify.</p></body></html>";
                                } else {
                                    char errBuf[512] = {};
                                    std::snprintf(
                                        errBuf, sizeof(errBuf),
                                        "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
                                        "<html><body style='font-family:Segoe UI,sans-serif;background:#121212;color:#fff;text-align:center;padding:60px;'>"
                                        "<h2 style='color:#ff5c5c;'>Error al conectar con Spotify</h2>"
                                        "<p>stateOk=%d | codeLen=%d | httpStatus=%lu</p>"
                                        "<p>Comprueba tu Client ID y la Redirect URI (http://127.0.0.1:8888/callback).</p></body></html>",
                                        stateOk ? 1 : 0,
                                        static_cast<int>(authCode.size()),
                                        static_cast<unsigned long>(tokenStatus)
                                    );
                                    htmlResp = errBuf;
                                }
                                send(clientSock, htmlResp.c_str(), static_cast<int>(htmlResp.size()), 0);
                            }
                            closesocket(clientSock);
                            break;
                        }
                    }
                }
            }
            closesocket(listenSock);
        }
        WSACleanup();
    }

    {
        std::lock_guard<std::mutex> lock(g_api.mtx);
        g_api.authInProgress = false;
    }

    notifyHwnd = g_hwnd.load();
    if (notifyHwnd) PostMessageW(notifyHwnd, WM_APP_API_UPDATED, 0, 0);
    return 0;
}

static void StartSpotifyOAuthLogin() {
    HANDLE h = CreateThread(nullptr, 0, OAuthLoginThreadProc, nullptr, 0, nullptr);
    if (h) CloseHandle(h);
}

// Hilo de fondo dedicado a la Spotify Web API (nunca bloquea la UI ni explorer.exe)
static DWORD WINAPI SpotifyApiWorkerProc(LPVOID) {
    ULONGLONG lastPollTick = 0;

    while (!g_shuttingDown.load()) {
        Sleep(50);

        ModSettings s = GetSettingsSnapshot();
        if (!ShouldUseSpotifyApi(s)) continue;

        bool doWrite = false;
        int writeVol = 100;
        bool doPoll = false;
        ULONGLONG now = GetTickCount64();

        {
            std::lock_guard<std::mutex> lock(g_api.mtx);
            if (!g_api.authorized) continue;

            // Debounce de 160 ms al arrastrar el slider para evitar errores 429
            if (g_api.pendingVolumeWrite && (now - g_api.lastVolumeRequestTick) >= 160) {
                doWrite = true;
                writeVol = g_api.pendingVolumePercent;
                g_api.pendingVolumeWrite = false;
                g_api.lastVolumeSentTick = now;
            } else if (g_api.forcePollNow ||
                       (g_api.forcePollAtTick != 0 && now >= g_api.forcePollAtTick) ||
                       (g_barVisibleFlag.load() &&
                        (now - lastPollTick) >= 1500 &&
                        (now - g_api.lastVolumeSentTick) >= 1200)) {
                doPoll = true;
                g_api.forcePollNow = false;
                g_api.forcePollAtTick = 0;
            }
        }

        if (doWrite) {
            SpotifyApiSetVolume(writeVol);
        } else if (doPoll) {
            lastPollTick = GetTickCount64();
            SpotifyApiPollPlayer();
        }
    }

    return 0;
}

// ============================================================================
// Detección de Spotify (clásico y Microsoft Store) y control de reproducción
// ============================================================================

struct SpotifyState {
    bool isRunning = false;
    bool triggerAllowed = false;
    bool isPlaying = false;
    std::vector<DWORD> pids;
    HWND mainHwnd = nullptr;
};

static std::vector<DWORD> GetSpotifyProcessIds() {
    std::vector<DWORD> pids;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return pids;

    PROCESSENTRY32W entry = {};
    entry.dwSize = sizeof(entry);

    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (_wcsicmp(entry.szExeFile, L"Spotify.exe") == 0) {
                pids.push_back(entry.th32ProcessID);
            }
        } while (Process32NextW(snapshot, &entry));
    }

    CloseHandle(snapshot);
    return pids;
}

static bool ContainsPid(const std::vector<DWORD>& pids, DWORD pid) {
    return std::find(pids.begin(), pids.end(), pid) != pids.end();
}

struct EnumSpotifyCtx {
    const std::vector<DWORD>* pids;
    HWND bestHwnd;
};

static BOOL CALLBACK EnumSpotifyWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<EnumSpotifyCtx*>(lParam);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!ContainsPid(*ctx->pids, pid)) return TRUE;
    if (GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;

    wchar_t className[64] = {};
    GetClassNameW(hwnd, className, 64);
    bool isChromeWidget = (wcsncmp(className, L"Chrome_WidgetWin_", 17) == 0);

    wchar_t title[256] = {};
    int titleLen = GetWindowTextW(hwnd, title, 256);

    if (isChromeWidget && titleLen > 0) {
        ctx->bestHwnd = hwnd;
        return FALSE;
    }
    if (isChromeWidget && !ctx->bestHwnd) {
        ctx->bestHwnd = hwnd;
    }
    return TRUE;
}

static HWND FindSpotifyMainWindow(const std::vector<DWORD>& pids) {
    if (pids.empty()) return nullptr;
    EnumSpotifyCtx ctx = {&pids, nullptr};
    EnumWindows(EnumSpotifyWindowsProc, reinterpret_cast<LPARAM>(&ctx));
    return ctx.bestHwnd;
}

static bool IsWindowFullscreen(HWND hwnd) {
    if (!hwnd || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return false;

    RECT rcWindow = {};
    if (!GetWindowRect(hwnd, &rcWindow)) return false;

    HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMon, &mi)) return false;

    return rcWindow.left <= mi.rcMonitor.left &&
           rcWindow.top <= mi.rcMonitor.top &&
           rcWindow.right >= mi.rcMonitor.right &&
           rcWindow.bottom >= mi.rcMonitor.bottom;
}

static bool InferPlayingFromTitle(HWND spotifyHwnd) {
    if (!spotifyHwnd) return false;
    wchar_t title[256] = {};
    int len = GetWindowTextW(spotifyHwnd, title, 256);
    if (len <= 0) return false;

    if (_wcsicmp(title, L"Spotify") == 0 ||
        _wcsicmp(title, L"Spotify Free") == 0 ||
        _wcsicmp(title, L"Spotify Premium") == 0) {
        return false;
    }
    return (wcsstr(title, L" - ") != nullptr);
}

static void SendSpotifyMediaCommand(HWND spotifyHwnd, WORD appCommand, BYTE fallbackVk) {
    if (spotifyHwnd && IsWindow(spotifyHwnd)) {
        PostMessageW(spotifyHwnd, WM_APPCOMMAND, 0, MAKELPARAM(0, appCommand));
        return;
    }
    keybd_event(fallbackVk, 0, 0, 0);
    keybd_event(fallbackVk, 0, KEYEVENTF_KEYUP, 0);
}

// ============================================================================
// Core Audio / WASAPI (modo alternativo / respaldo sin Client ID)
// ============================================================================

struct SpotifyAudioInfo {
    bool sessionFound = false;
    bool sessionActive = false;
    float volume = 1.0f;
    bool muted = false;
};

static bool IsSpotifyAudioSession(IAudioSessionControl2* ctrl2, const std::vector<DWORD>& spotifyPids) {
    DWORD sessionPid = 0;
    if (SUCCEEDED(ctrl2->GetProcessId(&sessionPid)) && sessionPid != 0) {
        if (ContainsPid(spotifyPids, sessionPid)) return true;
    }

    LPWSTR sessionId = nullptr;
    bool matchedById = false;
    if (SUCCEEDED(ctrl2->GetSessionIdentifier(&sessionId)) && sessionId) {
        std::wstring idLower(sessionId);
        for (wchar_t& ch : idLower) ch = towlower(ch);
        if (idLower.find(L"spotify.exe") != std::wstring::npos) matchedById = true;
        CoTaskMemFree(sessionId);
    }
    return matchedById;
}

static void QuerySpotifyAudioOnDevice(IMMDevice* device,
                                      const std::vector<DWORD>& spotifyPids,
                                      SpotifyAudioInfo& info) {
    if (!device) return;
    ComPtr<IAudioSessionManager2> sessionMgr;
    if (FAILED(device->Activate(kIidIAudioSessionManager2, CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(sessionMgr.Put())))) return;

    ComPtr<IAudioSessionEnumerator> sessionEnum;
    if (FAILED(sessionMgr->GetSessionEnumerator(sessionEnum.Put()))) return;

    int count = 0;
    if (FAILED(sessionEnum->GetCount(&count))) return;

    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> ctrl;
        if (FAILED(sessionEnum->GetSession(i, ctrl.Put())) || !ctrl) continue;

        AudioSessionState state = AudioSessionStateInactive;
        ctrl->GetState(&state);
        if (state == AudioSessionStateExpired) continue;

        ComPtr<IAudioSessionControl2> ctrl2;
        if (FAILED(ctrl->QueryInterface(kIidIAudioSessionControl2,
                                        reinterpret_cast<void**>(ctrl2.Put())))) continue;
        if (!IsSpotifyAudioSession(ctrl2.Get(), spotifyPids)) continue;

        bool isActive = (state == AudioSessionStateActive);
        ComPtr<ISimpleAudioVolume> simpleVol;
        if (SUCCEEDED(ctrl->QueryInterface(kIidISimpleAudioVolume,
                                           reinterpret_cast<void**>(simpleVol.Put())))) {
            float vol = 1.0f;
            BOOL muted = FALSE;
            simpleVol->GetMasterVolume(&vol);
            simpleVol->GetMute(&muted);

            if (!info.sessionFound || (isActive && !info.sessionActive)) {
                info.sessionFound = true;
                info.sessionActive = isActive;
                info.volume = ClampVal(vol, 0.0f, 1.0f);
                info.muted = (muted != FALSE);
            }
        }
    }
}

static SpotifyAudioInfo QuerySpotifyAudioWasapi(const std::vector<DWORD>& spotifyPids) {
    SpotifyAudioInfo info;
    if (spotifyPids.empty()) return info;

    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator,
                                reinterpret_cast<void**>(enumerator.Put())))) return info;

    ComPtr<IMMDevice> defaultDev;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, defaultDev.Put()))) {
        QuerySpotifyAudioOnDevice(defaultDev.Get(), spotifyPids, info);
        if (info.sessionFound && info.sessionActive) return info;
    }

    ComPtr<IMMDeviceCollection> collection;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, collection.Put()))) {
        UINT devCount = 0;
        if (SUCCEEDED(collection->GetCount(&devCount))) {
            for (UINT d = 0; d < devCount; ++d) {
                ComPtr<IMMDevice> dev;
                if (SUCCEEDED(collection->Item(d, dev.Put())) && dev) {
                    QuerySpotifyAudioOnDevice(dev.Get(), spotifyPids, info);
                    if (info.sessionFound && info.sessionActive) break;
                }
            }
        }
    }
    return info;
}

static bool ApplySpotifyAudioOnDevice(IMMDevice* device,
                                      const std::vector<DWORD>& spotifyPids,
                                      bool changeVolume,
                                      float clampedVol,
                                      bool changeMute,
                                      bool newMute) {
    if (!device) return false;
    ComPtr<IAudioSessionManager2> sessionMgr;
    if (FAILED(device->Activate(kIidIAudioSessionManager2, CLSCTX_ALL, nullptr,
                                reinterpret_cast<void**>(sessionMgr.Put())))) return false;

    ComPtr<IAudioSessionEnumerator> sessionEnum;
    if (FAILED(sessionMgr->GetSessionEnumerator(sessionEnum.Put()))) return false;

    int count = 0;
    if (FAILED(sessionEnum->GetCount(&count))) return false;

    bool applied = false;
    for (int i = 0; i < count; ++i) {
        ComPtr<IAudioSessionControl> ctrl;
        if (FAILED(sessionEnum->GetSession(i, ctrl.Put())) || !ctrl) continue;

        AudioSessionState state = AudioSessionStateInactive;
        ctrl->GetState(&state);
        if (state == AudioSessionStateExpired) continue;

        ComPtr<IAudioSessionControl2> ctrl2;
        if (FAILED(ctrl->QueryInterface(kIidIAudioSessionControl2,
                                        reinterpret_cast<void**>(ctrl2.Put())))) continue;
        if (!IsSpotifyAudioSession(ctrl2.Get(), spotifyPids)) continue;

        ComPtr<ISimpleAudioVolume> simpleVol;
        if (SUCCEEDED(ctrl->QueryInterface(kIidISimpleAudioVolume,
                                           reinterpret_cast<void**>(simpleVol.Put())))) {
            if (changeVolume) simpleVol->SetMasterVolume(clampedVol, nullptr);
            if (changeMute) simpleVol->SetMute(newMute ? TRUE : FALSE, nullptr);
            applied = true;
        }
    }
    return applied;
}

static bool ApplySpotifyAudioWasapi(const std::vector<DWORD>& spotifyPids,
                                    bool changeVolume,
                                    float newVolume,
                                    bool changeMute,
                                    bool newMute) {
    if (spotifyPids.empty()) return false;

    ComPtr<IMMDeviceEnumerator> enumerator;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                kIidIMMDeviceEnumerator,
                                reinterpret_cast<void**>(enumerator.Put())))) return false;

    bool applied = false;
    float clampedVol = ClampVal(newVolume, 0.0f, 1.0f);

    ComPtr<IMMDeviceCollection> collection;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, collection.Put()))) {
        UINT devCount = 0;
        if (SUCCEEDED(collection->GetCount(&devCount))) {
            for (UINT d = 0; d < devCount; ++d) {
                ComPtr<IMMDevice> dev;
                if (SUCCEEDED(collection->Item(d, dev.Put())) && dev) {
                    if (ApplySpotifyAudioOnDevice(dev.Get(), spotifyPids,
                                                  changeVolume, clampedVol,
                                                  changeMute, newMute)) {
                        applied = true;
                    }
                }
            }
        }
    }
    return applied;
}

// ============================================================================
// Estado de la interfaz gráfica y zonas interactivas
// ============================================================================

enum class ControlId {
    None = 0,
    Prev,
    PlayPause,
    Next,
    Mute,
    VolDown,
    VolSlider,
    VolUp,
    VolLabel
};

struct ControlRects {
    Gdiplus::RectF pill;
    Gdiplus::RectF art;
    Gdiplus::RectF dot;
    Gdiplus::RectF prev;
    Gdiplus::RectF playPause;
    Gdiplus::RectF next;
    Gdiplus::RectF divider;
    Gdiplus::RectF mute;
    Gdiplus::RectF volDown;
    Gdiplus::RectF volSliderHit;
    Gdiplus::RectF volSliderTrack;
    Gdiplus::RectF volUp;
    Gdiplus::RectF volLabel;
};

struct BarRuntime {
    HWND hwnd = nullptr;
    ModSettings settings;
    SpotifyState spotify;
    SpotifyAudioInfo audio;

    // Estado visual de conexión Web API
    bool apiNeedsLogin = false;
    bool apiAuthBusy = false;

    // Carátula de la canción actual y su animación estilo Dynamic Island [0.0..1.0]
    Gdiplus::Bitmap* coverBitmap = nullptr;
    uint32_t loadedCoverVersion = 0;
    bool artTargetVisible = false;
    float artAnimProgress = 0.0f;

    bool isShown = false;
    bool targetVisible = false;
    bool hideTimerActive = false;
    bool mousePollActive = false;
    int audioSyncCounter = 0;
    int hotZoneDwellTicks = 0;
    float animProgress = 0.0f;

    ControlId hovered = ControlId::None;
    ControlId pressed = ControlId::None;
    bool draggingSlider = false;

    RECT monitorRect = {};
    int baseX = 0;

    ControlRects layout;

    ~BarRuntime() {
        if (coverBitmap) {
            delete coverBitmap;
            coverBitmap = nullptr;
        }
    }
};

static BarRuntime* g_bar = nullptr;
static HANDLE g_uiThread = nullptr;
static DWORD g_uiThreadId = 0;
static HANDLE g_singleInstanceMutex = nullptr;

// Función de suavizado cúbico (Ease-Out) estilo macOS
static float EaseOutCubic(float t) {
    float inv = 1.0f - t;
    return 1.0f - inv * inv * inv;
}

// Decodifica los bytes JPEG/PNG descargados y los pre-escala a 64x64 PARGB para
// renderizado instantáneo a 60 FPS sin mantener streams abiertos.
static Gdiplus::Bitmap* DecodeCoverBitmapFromBytes(const std::vector<unsigned char>& bytes) {
    if (bytes.empty()) return nullptr;

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes.size());
    if (!hMem) return nullptr;

    void* dst = GlobalLock(hMem);
    if (!dst) {
        GlobalFree(hMem);
        return nullptr;
    }
    std::memcpy(dst, bytes.data(), bytes.size());
    GlobalUnlock(hMem);

    IStream* pStream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(hMem, TRUE, &pStream)) || !pStream) {
        GlobalFree(hMem);
        return nullptr;
    }

    Gdiplus::Bitmap* decoded = Gdiplus::Bitmap::FromStream(pStream, FALSE);
    Gdiplus::Bitmap* scaled = nullptr;

    if (decoded && decoded->GetLastStatus() == Gdiplus::Ok) {
        scaled = new Gdiplus::Bitmap(64, 64, PixelFormat32bppPARGB);
        if (scaled->GetLastStatus() == Gdiplus::Ok) {
            Gdiplus::Graphics g(scaled);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.DrawImage(decoded, 0, 0, 64, 64);
        } else {
            delete scaled;
            scaled = nullptr;
        }
    }

    delete decoded;
    pStream->Release();
    return scaled;
}

static void UpdateArtAnimationTarget(BarRuntime& bar) {
    bool wantArt = bar.spotify.isPlaying && (bar.coverBitmap != nullptr);
    if (wantArt != bar.artTargetVisible) {
        bar.artTargetVisible = wantArt;
        if (bar.hwnd && bar.isShown) {
            SetTimer(bar.hwnd, IDT_ANIMATION, 16, nullptr);
        }
    }
}

static void SyncUiFromAudioSource(BarRuntime& bar) {
    if (ShouldUseSpotifyApi(bar.settings)) {
        std::vector<unsigned char> newCoverBytes;
        uint32_t newCoverVer = 0;

        {
            std::lock_guard<std::mutex> lock(g_api.mtx);
            bar.apiNeedsLogin = !g_api.authorized;
            bar.apiAuthBusy = g_api.authInProgress;
            if (g_api.authorized) {
                bar.audio.sessionFound = g_api.hasVolumeData;
                bar.audio.volume = static_cast<float>(g_api.volumePercent) / 100.0f;
                bar.audio.muted = g_api.isMuted;
                if (g_api.hasVolumeData) {
                    bar.spotify.isPlaying = g_api.isPlaying;
                } else {
                    bar.spotify.isPlaying = InferPlayingFromTitle(bar.spotify.mainHwnd);
                }
                if (g_api.coverVersion != bar.loadedCoverVersion && !g_api.coverBytes.empty()) {
                    newCoverBytes = g_api.coverBytes;
                    newCoverVer = g_api.coverVersion;
                }
            }
        }

        if (!newCoverBytes.empty()) {
            Gdiplus::Bitmap* bmp = DecodeCoverBitmapFromBytes(newCoverBytes);
            if (bmp) {
                delete bar.coverBitmap;
                bar.coverBitmap = bmp;
                bar.loadedCoverVersion = newCoverVer;
            }
        }
    } else {
        bar.apiNeedsLogin = false;
        bar.apiAuthBusy = false;
        SpotifyAudioInfo fresh = QuerySpotifyAudioWasapi(bar.spotify.pids);
        if (fresh.sessionFound) {
            bar.audio = fresh;
        }
        bar.spotify.isPlaying = bar.audio.sessionActive || InferPlayingFromTitle(bar.spotify.mainHwnd);
    }

    UpdateArtAnimationTarget(bar);
}

static void ComputeControlLayout(BarRuntime& bar) {
    ControlRects& r = bar.layout;
    const float artEased = EaseOutCubic(ClampVal(bar.artAnimProgress, 0.0f, 1.0f));
    const float curPillW = static_cast<float>(kBasePillWidth) +
                           static_cast<float>(kArtExtraWidth) * artEased;
    const float ph = static_cast<float>(kPillHeight);
    const float oy = static_cast<float>(kShadowPad);

    float ox = 0.0f;
    if (bar.settings.horizontalPos == HorizontalPos::Left) {
        ox = static_cast<float>(kShadowPad);
    } else if (bar.settings.horizontalPos == HorizontalPos::Right) {
        ox = static_cast<float>(kShadowPad + kPillWidth) - curPillW;
    } else {
        ox = (static_cast<float>(kWndWidth) - curPillW) * 0.5f;
    }

    r.pill = Gdiplus::RectF(ox, oy, curPillW, ph);
    const float cy = oy + ph * 0.5f;

    // Carátula redondeada a la izquierda (30x30) y desplazamiento suave del resto de botones
    r.art = Gdiplus::RectF(ox + 8.0f, cy - 15.0f, 30.0f, 30.0f);
    const float shift = 20.0f * artEased;

    r.dot       = Gdiplus::RectF(ox + 14.0f, cy - 3.5f, 7.0f, 7.0f);
    r.prev      = Gdiplus::RectF(ox + 28.0f + shift, cy - 14.0f, 28.0f, 28.0f);
    r.playPause = Gdiplus::RectF(ox + 60.0f + shift, cy - 15.0f, 30.0f, 30.0f);
    r.next      = Gdiplus::RectF(ox + 94.0f + shift, cy - 14.0f, 28.0f, 28.0f);
    r.divider   = Gdiplus::RectF(ox + 130.0f + shift, cy - 10.0f, 1.0f, 20.0f);

    r.mute           = Gdiplus::RectF(ox + 138.0f + shift, cy - 14.0f, 28.0f, 28.0f);
    r.volDown        = Gdiplus::RectF(ox + 168.0f + shift, cy - 12.0f, 24.0f, 24.0f);
    r.volSliderHit   = Gdiplus::RectF(ox + 195.0f + shift, cy - 12.0f, 74.0f, 24.0f);
    r.volSliderTrack = Gdiplus::RectF(ox + 198.0f + shift, cy - 2.5f, 68.0f, 5.0f);
    r.volUp          = Gdiplus::RectF(ox + 272.0f + shift, cy - 12.0f, 24.0f, 24.0f);
    r.volLabel       = Gdiplus::RectF(ox + 298.0f + shift, cy - 10.0f, 42.0f, 20.0f);
}

static bool PtInRectF(const Gdiplus::RectF& rc, float x, float y) {
    return x >= rc.X && x <= (rc.X + rc.Width) &&
           y >= rc.Y && y <= (rc.Y + rc.Height);
}

static ControlId HitTestControls(const ControlRects& r, int mx, int my) {
    float fx = static_cast<float>(mx);
    float fy = static_cast<float>(my);

    if (PtInRectF(r.prev, fx, fy))         return ControlId::Prev;
    if (PtInRectF(r.playPause, fx, fy))    return ControlId::PlayPause;
    if (PtInRectF(r.next, fx, fy))         return ControlId::Next;
    if (PtInRectF(r.mute, fx, fy))         return ControlId::Mute;
    if (PtInRectF(r.volDown, fx, fy))      return ControlId::VolDown;
    if (PtInRectF(r.volSliderHit, fx, fy)) return ControlId::VolSlider;
    if (PtInRectF(r.volUp, fx, fy))        return ControlId::VolUp;
    if (PtInRectF(r.volLabel, fx, fy))     return ControlId::VolLabel;
    return ControlId::None;
}

// ============================================================================
// Renderizado estilo macOS con GDI+ y UpdateLayeredWindow
// ============================================================================

static void AddRoundedRectPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rc, float radius) {
    float d = radius * 2.0f;
    if (d > rc.Width) d = rc.Width;
    if (d > rc.Height) d = rc.Height;

    path.AddArc(rc.X, rc.Y, d, d, 180.0f, 90.0f);
    path.AddArc(rc.X + rc.Width - d, rc.Y, d, d, 270.0f, 90.0f);
    path.AddArc(rc.X + rc.Width - d, rc.Y + rc.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(rc.X, rc.Y + rc.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

static void DrawButtonHover(Gdiplus::Graphics& g,
                            const Gdiplus::RectF& rc,
                            bool isHovered,
                            bool isPressed,
                            bool isAccentCircle,
                            bool isDark) {
    if (!isHovered && !isPressed && !isAccentCircle) return;

    BYTE alpha = 0;
    if (isAccentCircle) {
        alpha = isPressed ? 58 : (isHovered ? 44 : 26);
    } else {
        alpha = isPressed ? 48 : 28;
    }

    Gdiplus::Color fill = isDark
        ? Gdiplus::Color(alpha, 255, 255, 255)
        : Gdiplus::Color(alpha, 0, 0, 0);

    Gdiplus::SolidBrush brush(fill);
    g.FillEllipse(&brush, rc);
}

static void DrawPrevIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& rc, const Gdiplus::Color& color) {
    float cx = rc.X + rc.Width * 0.5f;
    float cy = rc.Y + rc.Height * 0.5f;
    Gdiplus::SolidBrush brush(color);
    g.FillRectangle(&brush, cx - 6.0f, cy - 5.0f, 2.0f, 10.0f);
    Gdiplus::PointF tri[3] = {
        {cx - 3.5f, cy},
        {cx + 5.5f, cy - 5.2f},
        {cx + 5.5f, cy + 5.2f}
    };
    g.FillPolygon(&brush, tri, 3);
}

static void DrawNextIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& rc, const Gdiplus::Color& color) {
    float cx = rc.X + rc.Width * 0.5f;
    float cy = rc.Y + rc.Height * 0.5f;
    Gdiplus::SolidBrush brush(color);
    Gdiplus::PointF tri[3] = {
        {cx + 3.5f, cy},
        {cx - 5.5f, cy - 5.2f},
        {cx - 5.5f, cy + 5.2f}
    };
    g.FillPolygon(&brush, tri, 3);
    g.FillRectangle(&brush, cx + 4.0f, cy - 5.0f, 2.0f, 10.0f);
}

static void DrawPlayPauseIcon(Gdiplus::Graphics& g,
                              const Gdiplus::RectF& rc,
                              bool isPlaying,
                              const Gdiplus::Color& color) {
    float cx = rc.X + rc.Width * 0.5f;
    float cy = rc.Y + rc.Height * 0.5f;
    Gdiplus::SolidBrush brush(color);

    if (isPlaying) {
        Gdiplus::GraphicsPath p1, p2;
        AddRoundedRectPath(p1, Gdiplus::RectF(cx - 4.8f, cy - 6.0f, 3.2f, 12.0f), 1.4f);
        AddRoundedRectPath(p2, Gdiplus::RectF(cx + 1.6f, cy - 6.0f, 3.2f, 12.0f), 1.4f);
        g.FillPath(&brush, &p1);
        g.FillPath(&brush, &p2);
    } else {
        Gdiplus::PointF tri[3] = {
            {cx - 4.0f, cy - 6.2f},
            {cx - 4.0f, cy + 6.2f},
            {cx + 6.2f, cy}
        };
        g.FillPolygon(&brush, tri, 3);
    }
}

static void DrawSpeakerIcon(Gdiplus::Graphics& g,
                            const Gdiplus::RectF& rc,
                            float volume,
                            bool muted,
                            const Gdiplus::Color& color,
                            const Gdiplus::Color& muteColor) {
    float cx = rc.X + rc.Width * 0.5f;
    float cy = rc.Y + rc.Height * 0.5f;

    Gdiplus::Color baseColor = muted ? muteColor : color;
    Gdiplus::SolidBrush brush(baseColor);

    Gdiplus::PointF speaker[6] = {
        {cx - 7.5f, cy - 2.6f},
        {cx - 4.2f, cy - 2.6f},
        {cx - 0.5f, cy - 6.0f},
        {cx - 0.5f, cy + 6.0f},
        {cx - 4.2f, cy + 2.6f},
        {cx - 7.5f, cy + 2.6f}
    };
    g.FillPolygon(&brush, speaker, 6);

    Gdiplus::Pen pen(baseColor, 1.6f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);

    if (muted || volume <= 0.001f) {
        g.DrawLine(&pen, cx + 2.0f, cy - 3.0f, cx + 7.0f, cy + 3.0f);
        g.DrawLine(&pen, cx + 7.0f, cy - 3.0f, cx + 2.0f, cy + 3.0f);
    } else {
        if (volume > 0.01f) {
            g.DrawArc(&pen, cx - 2.5f, cy - 4.0f, 7.0f, 8.0f, -45.0f, 90.0f);
        }
        if (volume > 0.45f) {
            g.DrawArc(&pen, cx - 3.5f, cy - 6.5f, 11.5f, 13.0f, -45.0f, 90.0f);
        }
    }
}

static void DrawMinusIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& rc, const Gdiplus::Color& color) {
    float cx = rc.X + rc.Width * 0.5f;
    float cy = rc.Y + rc.Height * 0.5f;
    Gdiplus::Pen pen(color, 1.8f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&pen, cx - 4.2f, cy, cx + 4.2f, cy);
}

static void DrawPlusIcon(Gdiplus::Graphics& g, const Gdiplus::RectF& rc, const Gdiplus::Color& color) {
    float cx = rc.X + rc.Width * 0.5f;
    float cy = rc.Y + rc.Height * 0.5f;
    Gdiplus::Pen pen(color, 1.8f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&pen, cx - 4.2f, cy, cx + 4.2f, cy);
    g.DrawLine(&pen, cx, cy - 4.2f, cx, cy + 4.2f);
}

static void ComputeWindowOrigin(BarRuntime& bar, int& outX, int& outY) {
    const int monLeft  = bar.monitorRect.left;
    const int monRight = bar.monitorRect.right;
    const int monTop   = bar.monitorRect.top;

    if (bar.settings.horizontalPos == HorizontalPos::Left) {
        outX = monLeft + bar.settings.marginX - kShadowPad;
    } else if (bar.settings.horizontalPos == HorizontalPos::Right) {
        outX = monRight - bar.settings.marginX - kPillWidth - kShadowPad;
    } else {
        int monW = monRight - monLeft;
        outX = monLeft + (monW - kWndWidth) / 2;
    }

    float eased = EaseOutCubic(ClampVal(bar.animProgress, 0.0f, 1.0f));
    float hiddenY  = static_cast<float>(monTop - kPillHeight - kShadowPad - 4);
    float visibleY = static_cast<float>(monTop + bar.settings.marginY - kShadowPad);
    outY = static_cast<int>(std::round(hiddenY + (visibleY - hiddenY) * eased));
}

static void RenderBar(BarRuntime& bar) {
    if (!bar.hwnd) return;

    // Recalcular layout dinámico según el progreso de expansión de la carátula
    ComputeControlLayout(bar);

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = kWndWidth;
    bmi.bmiHeader.biHeight      = -kWndHeight;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP hBmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ oldBmp = SelectObject(memDC, hBmp);

    {
        Gdiplus::Graphics g(memDC);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));

        const bool isDark = (bar.settings.theme == ThemeMode::Dark);
        const ControlRects& r = bar.layout;
        const float radius = r.pill.Height * 0.5f;

        // 1. Sombra ambiental suave
        for (int i = 5; i >= 1; --i) {
            float expand = static_cast<float>(i) * 1.8f;
            Gdiplus::RectF shadowRc(
                r.pill.X - expand * 0.5f,
                r.pill.Y + static_cast<float>(i) * 0.9f,
                r.pill.Width + expand,
                r.pill.Height + expand * 0.6f
            );
            Gdiplus::GraphicsPath shadowPath;
            AddRoundedRectPath(shadowPath, shadowRc, radius + expand * 0.35f);
            BYTE shadowAlpha = static_cast<BYTE>(isDark ? (16 - i * 2) : (13 - i * 2));
            Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(shadowAlpha, 0, 0, 0));
            g.FillPath(&shadowBrush, &shadowPath);
        }

        // 2. Fondo translúcido estilo macOS
        Gdiplus::GraphicsPath pillPath;
        AddRoundedRectPath(pillPath, r.pill, radius);

        Gdiplus::Color bgTop = isDark
            ? Gdiplus::Color(226, 36, 36, 40)
            : Gdiplus::Color(232, 250, 250, 252);
        Gdiplus::Color bgBottom = isDark
            ? Gdiplus::Color(236, 22, 22, 26)
            : Gdiplus::Color(238, 236, 236, 240);

        Gdiplus::LinearGradientBrush bgBrush(
            Gdiplus::PointF(r.pill.X, r.pill.Y),
            Gdiplus::PointF(r.pill.X, r.pill.Y + r.pill.Height),
            bgTop, bgBottom
        );
        g.FillPath(&bgBrush, &pillPath);

        // 3. Borde sutil de 1 px
        Gdiplus::Color borderColor = isDark
            ? Gdiplus::Color(48, 255, 255, 255)
            : Gdiplus::Color(36, 0, 0, 0);
        Gdiplus::Pen borderPen(borderColor, 1.0f);
        g.DrawPath(&borderPen, &pillPath);

        Gdiplus::Color iconPrimary = isDark
            ? Gdiplus::Color(242, 255, 255, 255)
            : Gdiplus::Color(235, 28, 28, 30);
        Gdiplus::Color iconSecondary = isDark
            ? Gdiplus::Color(185, 235, 235, 245)
            : Gdiplus::Color(175, 60, 60, 67);
        Gdiplus::Color muteRed = isDark
            ? Gdiplus::Color(240, 255, 92, 92)
            : Gdiplus::Color(230, 215, 45, 45);
        Gdiplus::Color spotifyGreen(255, 29, 185, 84);

        // 4. Carátula estilo Dynamic Island (con escala + fade) y punto indicador
        const float artEased = EaseOutCubic(ClampVal(bar.artAnimProgress, 0.0f, 1.0f));
        if (bar.coverBitmap && artEased > 0.01f) {
            // Escala suave de 0.55 -> 1.0 centrada en el hueco de la carátula
            float scale = 0.55f + 0.45f * artEased;
            float drawSize = r.art.Width * scale;
            float cx = r.art.X + r.art.Width * 0.5f;
            float cy = r.art.Y + r.art.Height * 0.5f;
            Gdiplus::RectF artRc(cx - drawSize * 0.5f, cy - drawSize * 0.5f, drawSize, drawSize);
            float artRadius = 7.0f * scale;

            Gdiplus::GraphicsPath artPath;
            AddRoundedRectPath(artPath, artRc, artRadius);

            // Dibujar la carátula recortada en cuadrado redondeado con opacidad animada
            Gdiplus::GraphicsState savedState = g.Save();
            g.SetClip(&artPath);
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);

            Gdiplus::ColorMatrix cm = {{
                {1.0f, 0.0f, 0.0f, 0.0f, 0.0f},
                {0.0f, 1.0f, 0.0f, 0.0f, 0.0f},
                {0.0f, 0.0f, 1.0f, 0.0f, 0.0f},
                {0.0f, 0.0f, 0.0f, artEased, 0.0f},
                {0.0f, 0.0f, 0.0f, 0.0f, 1.0f}
            }};
            Gdiplus::ImageAttributes imgAttr;
            imgAttr.SetColorMatrix(&cm, Gdiplus::ColorMatrixFlagsDefault, Gdiplus::ColorAdjustTypeBitmap);

            g.DrawImage(bar.coverBitmap, artRc, 0.0f, 0.0f, 64.0f, 64.0f, Gdiplus::UnitPixel, &imgAttr);
            g.Restore(savedState);

            // Borde sutil de cristal alrededor de la carátula
            BYTE artBorderAlpha = static_cast<BYTE>(std::round(65.0f * artEased));
            Gdiplus::Pen artBorder(
                isDark ? Gdiplus::Color(artBorderAlpha, 255, 255, 255)
                       : Gdiplus::Color(artBorderAlpha, 0, 0, 0),
                1.0f
            );
            g.DrawPath(&artBorder, &artPath);
        }

        // El punto indicador se desvanece suavemente cuando aparece la carátula
        if (artEased < 0.99f) {
            float dotAlphaScale = 1.0f - artEased;
            BYTE baseA = static_cast<BYTE>(std::round((bar.spotify.isPlaying ? 255.0f : (isDark ? 110.0f : 90.0f)) * dotAlphaScale));
            Gdiplus::Color dotColor = bar.spotify.isPlaying
                ? Gdiplus::Color(baseA, 29, 185, 84)
                : (isDark ? Gdiplus::Color(baseA, 255, 255, 255) : Gdiplus::Color(baseA, 0, 0, 0));
            if (bar.spotify.isPlaying) {
                BYTE haloA = static_cast<BYTE>(std::round(65.0f * dotAlphaScale));
                Gdiplus::SolidBrush haloBrush(Gdiplus::Color(haloA, 29, 185, 84));
                g.FillEllipse(&haloBrush, r.dot.X - 2.0f, r.dot.Y - 2.0f,
                              r.dot.Width + 4.0f, r.dot.Height + 4.0f);
            }
            Gdiplus::SolidBrush dotBrush(dotColor);
            g.FillEllipse(&dotBrush, r.dot);
        }

        // 5. Fondos hover de botones
        DrawButtonHover(g, r.prev, bar.hovered == ControlId::Prev,
                        bar.pressed == ControlId::Prev, false, isDark);
        DrawButtonHover(g, r.playPause, bar.hovered == ControlId::PlayPause,
                        bar.pressed == ControlId::PlayPause, true, isDark);
        DrawButtonHover(g, r.next, bar.hovered == ControlId::Next,
                        bar.pressed == ControlId::Next, false, isDark);
        DrawButtonHover(g, r.mute, bar.hovered == ControlId::Mute,
                        bar.pressed == ControlId::Mute, false, isDark);
        DrawButtonHover(g, r.volDown, bar.hovered == ControlId::VolDown,
                        bar.pressed == ControlId::VolDown, false, isDark);
        DrawButtonHover(g, r.volUp, bar.hovered == ControlId::VolUp,
                        bar.pressed == ControlId::VolUp, false, isDark);

        // 6. Iconos de reproducción
        DrawPrevIcon(g, r.prev, iconPrimary);
        DrawPlayPauseIcon(g, r.playPause, bar.spotify.isPlaying, iconPrimary);
        DrawNextIcon(g, r.next, iconPrimary);

        // 7. Separador vertical
        Gdiplus::SolidBrush divBrush(isDark ? Gdiplus::Color(38, 255, 255, 255)
                                            : Gdiplus::Color(30, 0, 0, 0));
        g.FillRectangle(&divBrush, r.divider);

        // 8. Controles de volumen
        float displayVol = bar.audio.muted ? 0.0f : bar.audio.volume;
        DrawSpeakerIcon(g, r.mute, bar.audio.volume, bar.audio.muted, iconPrimary, muteRed);
        DrawMinusIcon(g, r.volDown, iconSecondary);
        DrawPlusIcon(g, r.volUp, iconSecondary);

        Gdiplus::GraphicsPath trackPath;
        AddRoundedRectPath(trackPath, r.volSliderTrack, r.volSliderTrack.Height * 0.5f);
        Gdiplus::SolidBrush trackBgBrush(isDark ? Gdiplus::Color(55, 255, 255, 255)
                                                : Gdiplus::Color(42, 0, 0, 0));
        g.FillPath(&trackBgBrush, &trackPath);

        float fillW = r.volSliderTrack.Width * ClampVal(displayVol, 0.0f, 1.0f);
        if (fillW >= 2.0f) {
            Gdiplus::RectF fillRc(r.volSliderTrack.X, r.volSliderTrack.Y,
                                  fillW, r.volSliderTrack.Height);
            Gdiplus::GraphicsPath fillPath;
            AddRoundedRectPath(fillPath, fillRc, r.volSliderTrack.Height * 0.5f);
            Gdiplus::SolidBrush fillBrush(bar.hovered == ControlId::VolSlider || bar.draggingSlider
                                              ? spotifyGreen
                                              : iconPrimary);
            g.FillPath(&fillBrush, &fillPath);
        }

        if (bar.hovered == ControlId::VolSlider || bar.draggingSlider) {
            float thumbX = r.volSliderTrack.X + fillW;
            float thumbY = r.volSliderTrack.Y + r.volSliderTrack.Height * 0.5f;
            float thumbR = bar.draggingSlider ? 5.5f : 4.8f;

            Gdiplus::SolidBrush thumbShadow(Gdiplus::Color(60, 0, 0, 0));
            g.FillEllipse(&thumbShadow, thumbX - thumbR, thumbY - thumbR + 1.0f,
                          thumbR * 2.0f, thumbR * 2.0f);

            Gdiplus::SolidBrush thumbBrush(Gdiplus::Color(255, 255, 255, 255));
            g.FillEllipse(&thumbBrush, thumbX - thumbR, thumbY - thumbR,
                          thumbR * 2.0f, thumbR * 2.0f);
        }

        // 9. Etiqueta de volumen o botón "Login" si falta autorizar la Web API
        wchar_t volText[16] = {};
        Gdiplus::Color labelColor = iconSecondary;

        if (bar.apiNeedsLogin) {
            if (bar.apiAuthBusy) {
                std::wcsncpy(volText, L"...", 15);
            } else {
                std::wcsncpy(volText, L"Login", 15);
            }
            volText[15] = L'\0';
            labelColor = spotifyGreen;

            if (bar.hovered == ControlId::VolLabel) {
                Gdiplus::GraphicsPath badgePath;
                AddRoundedRectPath(badgePath, r.volLabel, 6.0f);
                Gdiplus::SolidBrush badgeBg(Gdiplus::Color(45, 29, 185, 84));
                g.FillPath(&badgeBg, &badgePath);
            }
        } else if (bar.audio.muted) {
            std::wcsncpy(volText, L"Mute", 15);
            volText[15] = L'\0';
            labelColor = muteRed;
        } else {
            int pct = static_cast<int>(std::round(bar.audio.volume * 100.0f));
            std::swprintf(volText, 16, L"%d%%", ClampVal(pct, 0, 100));
        }

        Gdiplus::Font font(L"Segoe UI Semibold", 8.5f, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::StringFormat fmt;
        fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
        fmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);

        Gdiplus::SolidBrush textBrush(labelColor);
        g.DrawString(volText, -1, &font, r.volLabel, &fmt, &textBrush);
    }

    int wndX = 0, wndY = 0;
    ComputeWindowOrigin(bar, wndX, wndY);

    POINT ptDst = {wndX, wndY};
    SIZE szWnd  = {kWndWidth, kWndHeight};
    POINT ptSrc = {0, 0};

    BLENDFUNCTION blend = {};
    blend.BlendOp             = AC_SRC_OVER;
    blend.BlendFlags          = 0;
    blend.SourceConstantAlpha = static_cast<BYTE>(
        ClampVal(static_cast<int>(std::round(bar.animProgress * 255.0f)), 0, 255)
    );
    blend.AlphaFormat         = AC_SRC_ALPHA;

    UpdateLayeredWindow(bar.hwnd, screenDC, &ptDst, &szWnd, memDC, &ptSrc, 0, &blend, ULW_ALPHA);

    SelectObject(memDC, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
}

// ============================================================================
// Animación, zona sensible (hot-zone) y estado de Spotify
// ============================================================================

static void RefreshMonitorRect(BarRuntime& bar) {
    POINT origin = {0, 0};
    HMONITOR hMon = MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(hMon, &mi)) {
        bar.monitorRect = mi.rcMonitor;
    } else {
        bar.monitorRect.left   = 0;
        bar.monitorRect.top    = 0;
        bar.monitorRect.right  = GetSystemMetrics(SM_CXSCREEN);
        bar.monitorRect.bottom = GetSystemMetrics(SM_CYSCREEN);
    }

    if (bar.settings.horizontalPos == HorizontalPos::Left) {
        bar.baseX = bar.monitorRect.left + bar.settings.marginX;
    } else if (bar.settings.horizontalPos == HorizontalPos::Right) {
        bar.baseX = bar.monitorRect.right - bar.settings.marginX - kPillWidth;
    } else {
        int monW = bar.monitorRect.right - bar.monitorRect.left;
        bar.baseX = bar.monitorRect.left + (monW - kPillWidth) / 2;
    }
}

static bool IsCursorInHotZone(const BarRuntime& bar, POINT pt) {
    // Zona sensible ajustada exactamente al ancho de la barra y al borde superior fino
    int left   = bar.baseX;
    int right  = bar.baseX + kPillWidth;
    int top    = bar.monitorRect.top;
    int bottom = bar.monitorRect.top + bar.settings.hotZoneHeight;
    return pt.x >= left && pt.x <= right && pt.y >= top && pt.y < bottom;
}

static bool IsCursorOverBarArea(const BarRuntime& bar, POINT pt) {
    int left   = bar.baseX - 10;
    int right  = bar.baseX + kPillWidth + 10;
    int top    = bar.monitorRect.top;
    int bottom = bar.monitorRect.top + bar.settings.marginY + kPillHeight + 12;
    return pt.x >= left && pt.x <= right && pt.y >= top && pt.y <= bottom;
}

static void StartShowBar(BarRuntime& bar) {
    if (bar.hideTimerActive) {
        KillTimer(bar.hwnd, IDT_HIDE_DELAY);
        bar.hideTimerActive = false;
    }

    if (bar.targetVisible && bar.isShown) return;

    bar.targetVisible = true;
    g_barVisibleFlag.store(true);

    if (ShouldUseSpotifyApi(bar.settings)) {
        std::lock_guard<std::mutex> lock(g_api.mtx);
        if (g_api.authorized) g_api.forcePollNow = true;
    }
    SyncUiFromAudioSource(bar);

    if (!bar.isShown) {
        bar.isShown = true;
        ShowWindow(bar.hwnd, SW_SHOWNOACTIVATE);
    }

    SetTimer(bar.hwnd, IDT_ANIMATION, 16, nullptr);
    RenderBar(bar);
}

static void StartHideBarImmediate(BarRuntime& bar) {
    if (bar.hideTimerActive) {
        KillTimer(bar.hwnd, IDT_HIDE_DELAY);
        bar.hideTimerActive = false;
    }

    if (!bar.targetVisible && !bar.isShown) return;

    bar.targetVisible = false;
    g_barVisibleFlag.store(false);
    bar.hovered = ControlId::None;
    bar.pressed = ControlId::None;
    if (bar.draggingSlider) {
        bar.draggingSlider = false;
        ReleaseCapture();
    }

    SetTimer(bar.hwnd, IDT_ANIMATION, 16, nullptr);
}

static void ScheduleHideBar(BarRuntime& bar) {
    if (!bar.targetVisible || bar.hideTimerActive) return;
    bar.hideTimerActive = true;
    SetTimer(bar.hwnd, IDT_HIDE_DELAY, static_cast<UINT>(bar.settings.hideDelayMs), nullptr);
}

static void StepAnimation(BarRuntime& bar) {
    constexpr float kShowStep = 0.12f;
    constexpr float kHideStep = 0.10f;
    constexpr float kArtStep  = 0.09f;  // ~180 ms expansión/contracción fluida estilo macOS

    bool stillAnimating = false;

    // 1. Animación vertical de entrada/salida de la barra
    if (bar.targetVisible) {
        if (bar.animProgress < 1.0f) {
            bar.animProgress += kShowStep;
            if (bar.animProgress >= 1.0f) {
                bar.animProgress = 1.0f;
            } else {
                stillAnimating = true;
            }
        }
    } else {
        bar.animProgress -= kHideStep;
        if (bar.animProgress <= 0.0f) {
            bar.animProgress = 0.0f;
            KillTimer(bar.hwnd, IDT_ANIMATION);
            ShowWindow(bar.hwnd, SW_HIDE);
            bar.isShown = false;
            return;
        }
        stillAnimating = true;
    }

    // 2. Animación horizontal + escala de la carátula (Dynamic Island)
    float artTarget = bar.artTargetVisible ? 1.0f : 0.0f;
    if (bar.artAnimProgress < artTarget) {
        bar.artAnimProgress += kArtStep;
        if (bar.artAnimProgress >= artTarget) {
            bar.artAnimProgress = artTarget;
        } else {
            stillAnimating = true;
        }
    } else if (bar.artAnimProgress > artTarget) {
        bar.artAnimProgress -= kArtStep;
        if (bar.artAnimProgress <= artTarget) {
            bar.artAnimProgress = artTarget;
        } else {
            stillAnimating = true;
        }
    }

    if (!stillAnimating) {
        KillTimer(bar.hwnd, IDT_ANIMATION);
    }

    RenderBar(bar);
}

static void UpdateSpotifyStatus(BarRuntime& bar) {
    bar.spotify.pids = GetSpotifyProcessIds();
    bar.spotify.isRunning = !bar.spotify.pids.empty();

    if (!bar.spotify.isRunning) {
        bar.spotify.triggerAllowed = false;
        bar.spotify.mainHwnd = nullptr;
        bar.spotify.isPlaying = false;

        if (bar.mousePollActive) {
            KillTimer(bar.hwnd, IDT_POLL_MOUSE);
            bar.mousePollActive = false;
        }
        if (bar.isShown || bar.targetVisible) {
            StartHideBarImmediate(bar);
        }
        return;
    }

    bar.spotify.mainHwnd = FindSpotifyMainWindow(bar.spotify.pids);

    HWND fg = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fg) GetWindowThreadProcessId(fg, &fgPid);

    bool spotifyInForeground = (fg != nullptr && ContainsPid(bar.spotify.pids, fgPid) && !IsIconic(fg));
    bool spotifyFullscreen   = spotifyInForeground && IsWindowFullscreen(fg);

    if (spotifyFullscreen || (bar.settings.hideWhenSpotifyFocused && spotifyInForeground)) {
        bar.spotify.triggerAllowed = false;
        if (bar.isShown || bar.targetVisible) {
            StartHideBarImmediate(bar);
        }
    } else {
        bar.spotify.triggerAllowed = true;
    }

    if (bar.isShown && !bar.draggingSlider) {
        SyncUiFromAudioSource(bar);
        RenderBar(bar);
    }

    if (!bar.mousePollActive) {
        SetTimer(bar.hwnd, IDT_POLL_MOUSE, 40, nullptr);
        bar.mousePollActive = true;
    }
}

// ============================================================================
// Acciones de controles (Spotify Web API o WASAPI)
// ============================================================================

static void SetVolumeValue(BarRuntime& bar, float ratio) {
    ratio = ClampVal(ratio, 0.0f, 1.0f);

    if (ShouldUseSpotifyApi(bar.settings)) {
        if (bar.apiNeedsLogin) {
            StartSpotifyOAuthLogin();
            return;
        }
        int pct = static_cast<int>(std::round(ratio * 100.0f));
        QueueSpotifyApiVolume(pct);
        bar.audio.volume = static_cast<float>(pct) / 100.0f;
        bar.audio.muted = (pct == 0);
        RenderBar(bar);
    } else {
        if (ApplySpotifyAudioWasapi(bar.spotify.pids, true, ratio, true, false)) {
            bar.audio.volume = ratio;
            bar.audio.muted = false;
            RenderBar(bar);
        }
    }
}

static void SetVolumeFromSliderX(BarRuntime& bar, int mouseX) {
    const auto& track = bar.layout.volSliderTrack;
    float ratio = (static_cast<float>(mouseX) - track.X) / track.Width;
    SetVolumeValue(bar, ratio);
}

static void AdjustSpotifyVolumeByStep(BarRuntime& bar, int direction) {
    float step = static_cast<float>(bar.settings.volumeStep) / 100.0f;
    float baseVol = bar.audio.muted ? 0.0f : bar.audio.volume;
    SetVolumeValue(bar, baseVol + step * static_cast<float>(direction));
}

static void ToggleSpotifyMute(BarRuntime& bar) {
    if (ShouldUseSpotifyApi(bar.settings)) {
        if (bar.apiNeedsLogin) {
            StartSpotifyOAuthLogin();
            return;
        }
        int targetPct = 0;
        {
            std::lock_guard<std::mutex> lock(g_api.mtx);
            if (g_api.isMuted || g_api.volumePercent == 0) {
                targetPct = ClampVal(g_api.preMuteVolume > 0 ? g_api.preMuteVolume : 50, 1, 100);
            } else {
                g_api.preMuteVolume = g_api.volumePercent;
                targetPct = 0;
            }
        }
        QueueSpotifyApiVolume(targetPct);
        bar.audio.volume = static_cast<float>(targetPct) / 100.0f;
        bar.audio.muted = (targetPct == 0);
        RenderBar(bar);
    } else {
        bool targetMute = !bar.audio.muted;
        if (ApplySpotifyAudioWasapi(bar.spotify.pids, false, 0.0f, true, targetMute)) {
            bar.audio.muted = targetMute;
            RenderBar(bar);
        }
    }
}

static void ScheduleQuickApiPoll(DWORD delayMs) {
    std::lock_guard<std::mutex> lock(g_api.mtx);
    if (g_api.authorized) {
        g_api.forcePollAtTick = GetTickCount64() + delayMs;
    }
}

static void ExecuteControlClick(BarRuntime& bar, ControlId id, int mouseX) {
    switch (id) {
        case ControlId::Prev:
            SendSpotifyMediaCommand(bar.spotify.mainHwnd, APPCOMMAND_MEDIA_PREVIOUSTRACK, VK_MEDIA_PREV_TRACK);
            ScheduleQuickApiPoll(450);
            break;

        case ControlId::PlayPause:
            SendSpotifyMediaCommand(bar.spotify.mainHwnd, APPCOMMAND_MEDIA_PLAY_PAUSE, VK_MEDIA_PLAY_PAUSE);
            bar.spotify.isPlaying = !bar.spotify.isPlaying;
            UpdateArtAnimationTarget(bar);
            ScheduleQuickApiPoll(450);
            RenderBar(bar);
            break;

        case ControlId::Next:
            SendSpotifyMediaCommand(bar.spotify.mainHwnd, APPCOMMAND_MEDIA_NEXTTRACK, VK_MEDIA_NEXT_TRACK);
            ScheduleQuickApiPoll(450);
            break;

        case ControlId::Mute:
            ToggleSpotifyMute(bar);
            break;

        case ControlId::VolDown:
            AdjustSpotifyVolumeByStep(bar, -1);
            break;

        case ControlId::VolUp:
            AdjustSpotifyVolumeByStep(bar, +1);
            break;

        case ControlId::VolSlider:
            SetVolumeFromSliderX(bar, mouseX);
            break;

        case ControlId::VolLabel:
            if (bar.apiNeedsLogin) {
                StartSpotifyOAuthLogin();
            }
            break;

        default:
            break;
    }
}

// ============================================================================
// Procedimiento de ventana Win32 (WndProc)
// ============================================================================

static LRESULT CALLBACK TopBarWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    BarRuntime* bar = g_bar;

    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_DISPLAYCHANGE:
            if (bar) {
                RefreshMonitorRect(*bar);
                if (bar->isShown) RenderBar(*bar);
            }
            return 0;

        case WM_APP_RELOAD_SETTINGS:
            if (bar) {
                std::string oldCid = bar->settings.spotifyClientId;
                bar->settings = GetSettingsSnapshot();
                if (oldCid != bar->settings.spotifyClientId) {
                    LoadTokensForClientId(bar->settings.spotifyClientId);
                }
                RefreshMonitorRect(*bar);
                UpdateSpotifyStatus(*bar);
                if (bar->isShown) RenderBar(*bar);
            }
            return 0;

        case WM_APP_API_UPDATED:
            if (bar && !bar->draggingSlider) {
                SyncUiFromAudioSource(*bar);
                if (bar->isShown) RenderBar(*bar);
            }
            return 0;

        case WM_APP_EXIT:
            DestroyWindow(hwnd);
            return 0;

        case WM_TIMER:
            if (!bar) return 0;

            if (wParam == IDT_CHECK_SPOTIFY) {
                UpdateSpotifyStatus(*bar);
            } else if (wParam == IDT_POLL_MOUSE) {
                if (!bar->spotify.triggerAllowed) return 0;

                // En modo WASAPI, refresco rápido (~160 ms) mientras la barra está visible
                if (bar->isShown && !bar->draggingSlider && !ShouldUseSpotifyApi(bar->settings)) {
                    if (++bar->audioSyncCounter >= 4) {
                        bar->audioSyncCounter = 0;
                        SpotifyAudioInfo fresh = QuerySpotifyAudioWasapi(bar->spotify.pids);
                        if (fresh.sessionFound) {
                            bool changed =
                                (std::fabs(fresh.volume - bar->audio.volume) > 0.005f) ||
                                (fresh.muted != bar->audio.muted) ||
                                (fresh.sessionActive != bar->audio.sessionActive);
                            if (changed) {
                                bar->audio = fresh;
                                bar->spotify.isPlaying =
                                    bar->audio.sessionActive || InferPlayingFromTitle(bar->spotify.mainHwnd);
                                RenderBar(*bar);
                            }
                        }
                    }
                }

                POINT pt = {};
                if (!GetCursorPos(&pt)) return 0;

                if (!bar->targetVisible) {
                    // No abrir si el usuario está arrastrando una ventana o pestaña (clic izquierdo pulsado)
                    bool draggingSomething = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                    if (!draggingSomething && IsCursorInHotZone(*bar, pt)) {
                        // Pequeño dwell de ~80 ms (2 ticks) para evitar disparos accidentales al cruzar rápido
                        if (++bar->hotZoneDwellTicks >= 2) {
                            bar->hotZoneDwellTicks = 0;
                            StartShowBar(*bar);
                        }
                    } else {
                        bar->hotZoneDwellTicks = 0;
                    }
                } else {
                    bar->hotZoneDwellTicks = 0;
                    if (bar->draggingSlider || IsCursorOverBarArea(*bar, pt)) {
                        if (bar->hideTimerActive) {
                            KillTimer(hwnd, IDT_HIDE_DELAY);
                            bar->hideTimerActive = false;
                        }
                    } else {
                        ScheduleHideBar(*bar);
                    }
                }
            } else if (wParam == IDT_ANIMATION) {
                StepAnimation(*bar);
            } else if (wParam == IDT_HIDE_DELAY) {
                KillTimer(hwnd, IDT_HIDE_DELAY);
                bar->hideTimerActive = false;
                POINT pt = {};
                if (!bar->draggingSlider && (!GetCursorPos(&pt) || !IsCursorOverBarArea(*bar, pt))) {
                    StartHideBarImmediate(*bar);
                }
            }
            return 0;

        case WM_MOUSEMOVE:
            if (bar) {
                int mx = GET_X_LPARAM(lParam);
                int my = GET_Y_LPARAM(lParam);

                if (bar->draggingSlider) {
                    SetVolumeFromSliderX(*bar, mx);
                    return 0;
                }

                ControlId hit = HitTestControls(bar->layout, mx, my);
                if (hit != bar->hovered) {
                    bar->hovered = hit;
                    RenderBar(*bar);
                }
            }
            return 0;

        case WM_LBUTTONDOWN:
            if (bar) {
                int mx = GET_X_LPARAM(lParam);
                int my = GET_Y_LPARAM(lParam);
                ControlId hit = HitTestControls(bar->layout, mx, my);
                bar->pressed = hit;

                if (hit == ControlId::VolSlider) {
                    if (bar->apiNeedsLogin) {
                        StartSpotifyOAuthLogin();
                    } else {
                        bar->draggingSlider = true;
                        SetCapture(hwnd);
                        SetVolumeFromSliderX(*bar, mx);
                    }
                } else if (hit != ControlId::None) {
                    RenderBar(*bar);
                }
            }
            return 0;

        case WM_LBUTTONUP:
            if (bar) {
                int mx = GET_X_LPARAM(lParam);
                int my = GET_Y_LPARAM(lParam);

                if (bar->draggingSlider) {
                    bar->draggingSlider = false;
                    ReleaseCapture();
                    bar->pressed = ControlId::None;
                    RenderBar(*bar);
                    return 0;
                }

                ControlId hit = HitTestControls(bar->layout, mx, my);
                if (hit != ControlId::None && hit == bar->pressed) {
                    ExecuteControlClick(*bar, hit, mx);
                }
                bar->pressed = ControlId::None;
                RenderBar(*bar);
            }
            return 0;

        case WM_CAPTURECHANGED:
            if (bar && bar->draggingSlider) {
                bar->draggingSlider = false;
                bar->pressed = ControlId::None;
                RenderBar(*bar);
            }
            return 0;

        case WM_MOUSEWHEEL:
            if (bar && bar->isShown) {
                short delta = GET_WHEEL_DELTA_WPARAM(wParam);
                if (delta > 0) AdjustSpotifyVolumeByStep(*bar, +1);
                else if (delta < 0) AdjustSpotifyVolumeByStep(*bar, -1);
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, IDT_CHECK_SPOTIFY);
            KillTimer(hwnd, IDT_POLL_MOUSE);
            KillTimer(hwnd, IDT_ANIMATION);
            KillTimer(hwnd, IDT_HIDE_DELAY);
            PostQuitMessage(0);
            return 0;

        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

// ============================================================================
// Hilo dedicado de UI
// ============================================================================

static DWORD WINAPI UiThreadProc(LPVOID) {
    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartupInput gdiInput;
    bool gdiInitialized = (Gdiplus::GdiplusStartup(&gdiplusToken, &gdiInput, nullptr) == Gdiplus::Ok);

    if (gdiInitialized) {
        HINSTANCE hInst = GetModuleHandleW(nullptr);

        WNDCLASSEXW wc = {};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = TopBarWndProc;
        wc.hInstance     = hInst;
        wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kWindowClassName;
        RegisterClassExW(&wc);

        {
            BarRuntime bar;
            bar.settings = GetSettingsSnapshot();
            LoadTokensForClientId(bar.settings.spotifyClientId);
            ComputeControlLayout(bar);
            RefreshMonitorRect(bar);

            DWORD exStyle = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
            HWND hwnd = CreateWindowExW(
                exStyle,
                kWindowClassName,
                L"Spotify macOS Top Bar",
                WS_POPUP,
                0, -kWndHeight, kWndWidth, kWndHeight,
                nullptr, nullptr, hInst, nullptr
            );

            if (hwnd) {
                bar.hwnd = hwnd;
                g_bar = &bar;
                g_hwnd.store(hwnd);

                BOOL disableTransitions = TRUE;
                DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED,
                                      &disableTransitions, sizeof(disableTransitions));
                BOOL excludePeek = TRUE;
                DwmSetWindowAttribute(hwnd, DWMWA_EXCLUDED_FROM_PEEK,
                                      &excludePeek, sizeof(excludePeek));

                UpdateSpotifyStatus(bar);
                SetTimer(hwnd, IDT_CHECK_SPOTIFY, 1000, nullptr);

                MSG msg = {};
                while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }

                g_hwnd.store(nullptr);
                g_bar = nullptr;
            }
        }

        UnregisterClassW(kWindowClassName, hInst);
        Gdiplus::GdiplusShutdown(gdiplusToken);
    }

    if (SUCCEEDED(hrCom)) {
        CoUninitialize();
    }

    return 0;
}

// ============================================================================
// Ciclo de vida oficial de Windhawk
// ============================================================================

BOOL Wh_ModInit() {
    Wh_Log(L"Inicializando Spotify macOS Top Bar v1.2.3...");

    g_singleInstanceMutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (!g_singleInstanceMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (g_singleInstanceMutex) {
            CloseHandle(g_singleInstanceMutex);
            g_singleInstanceMutex = nullptr;
        }
        return TRUE;
    }

    LoadSettings();
    g_shuttingDown.store(false);
    g_barVisibleFlag.store(false);

    g_uiThread = CreateThread(nullptr, 0, UiThreadProc, nullptr, 0, &g_uiThreadId);
    if (!g_uiThread) {
        ReleaseMutex(g_singleInstanceMutex);
        CloseHandle(g_singleInstanceMutex);
        g_singleInstanceMutex = nullptr;
        return FALSE;
    }

    g_apiThread = CreateThread(nullptr, 0, SpotifyApiWorkerProc, nullptr, 0, nullptr);
    return TRUE;
}

void Wh_ModUninit() {
    Wh_Log(L"Descargando Spotify macOS Top Bar...");
    g_shuttingDown.store(true);

    if (g_apiThread) {
        WaitForSingleObject(g_apiThread, 3000);
        CloseHandle(g_apiThread);
        g_apiThread = nullptr;
    }

    if (g_uiThread) {
        HWND hwnd = g_hwnd.load();
        if (hwnd) {
            PostMessageW(hwnd, WM_APP_EXIT, 0, 0);
        } else if (g_uiThreadId != 0) {
            PostThreadMessageW(g_uiThreadId, WM_QUIT, 0, 0);
        }

        WaitForSingleObject(g_uiThread, 3000);
        CloseHandle(g_uiThread);
        g_uiThread = nullptr;
        g_uiThreadId = 0;
    }

    if (g_singleInstanceMutex) {
        ReleaseMutex(g_singleInstanceMutex);
        CloseHandle(g_singleInstanceMutex);
        g_singleInstanceMutex = nullptr;
    }
}

void Wh_ModSettingsChanged() {
    Wh_Log(L"Recargando configuración de Spotify macOS Top Bar...");
    LoadSettings();

    HWND hwnd = g_hwnd.load();
    if (hwnd) {
        PostMessageW(hwnd, WM_APP_RELOAD_SETTINGS, 0, 0);
    }
}
