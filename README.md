# Spotify macOS Top Bar (mod de Windhawk)

Barra flotante minimalista, estilo macOS / Dynamic Island, en el borde superior de la pantalla para controlar Spotify sin quitar el foco a la app o juego que estés usando.

Controla la reproducción y el volumen de dos formas:

- **Volumen interno de Spotify (Web API, Premium)**: mueve el deslizador de volumen de la propia app. Necesita un Client ID gratuito de [developer.spotify.com](https://developer.spotify.com/dashboard) con la Redirect URI `http://127.0.0.1:8888/callback`. El token se guarda solo en tu PC (`%LOCALAPPDATA%\WindhawkSpotifyTopBar`).
- **Mezclador de Windows (WASAPI)**: controla solo el volumen de `Spotify.exe`, sin cuenta Premium.

Los pasos detallados están en la pestaña de detalles del mod dentro de Windhawk.

## Instalar

1. Instala [Windhawk](https://windhawk.net).
2. Pulsa **Create a New Mod** y sustituye todo el código por el de `spotify-macos-topbar.wh.cpp`.
3. Pulsa **Compile Mod** y después **Exit Editing Mode**.
4. Los ajustes están en Windhawk → el mod → **Settings**.
