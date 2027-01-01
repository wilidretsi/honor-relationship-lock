// HONOR & RELATIONSHIP LOCK - a VISE plugin for GTA VI 1.0.2.1, story mode only.
//
// Hold O for one second to lock or unlock the criminal profile of Jason and
// Lucia and their relationship. Tap O to see the state and the three values.
// It always starts unlocked unless the .ini says otherwise.
//
// How it works: the plugin hooks the eight game functions that change these
// values. While locked, those calls are skipped, so the change is never written.
// Loading a save uses other functions and is left alone. During a mission it
// steps aside and comes back after it.
//
// If the game is not build 1.0.2.1, or one function does not start with the
// expected bytes, nothing is hooked. No network, no save files touched.
// The only files written are HonorRelationshipLock.ini and, if log=1, HonorRelationshipLock.log.

#include <vise.hpp>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string>
#include <string_view>

namespace {

// ------------------------------------------------------------ opciones ---
struct Opciones {
    int tecla = 'O';
    std::string nombre_tecla = "O";
    double mantener = 1.0;      // segundos
    float segundos = 5.0f;      // lo que se ve el aviso
    bool numeros = true, espanol = false, misiones = true, registro = false, empezar = false, ayuda = true;
    double tras_mision = 10.0;  // tras una mision, antes de volver a bloquear
};
Opciones g_op;
std::wstring g_ini;

constexpr double CALMA = 2.0;    // tras una carga, antes de volver a bloquear

constexpr uint32_t kFecha = 0x6AF783D4u;
constexpr uint64_t kTamano = 0x0B06D000u;
constexpr uint64_t N_CARGANDO = 0x6F9A64F38E2B40A7ull;
constexpr uint64_t N_QUIEN = 0x726FFB7950D1EB82ull;
constexpr uint64_t N_VALOR_CRIMINAL = 0xDBC5FD94E329B1B7ull;
constexpr uint64_t N_NIVEL_CRIMINAL = 0x6FD083FFCF8D1155ull;
constexpr uint64_t N_VALOR_AMOR = 0x90E741FD01D39097ull;
constexpr uint64_t N_MISION = 0x5649534553544F02ull; // de VISE: lee la marca de mision del juego
constexpr uint32_t JASON = 0x257E5BACu, LUCIA = 0x2FE5AF54u;

vise::Host g_host;
vise_handle_t g_tick{}, g_hud{};
uint64_t g_base = 0;
HANDLE g_log = INVALID_HANDLE_VALUE;
bool g_listo = false;                // todas las funciones enganchadas
bool g_activo = false;               // lo que ha elegido el jugador
std::atomic<bool> g_bloquea{false};  // activo y con la partida en marcha

// -------------------------------------------- apuntes desde los ganchos ---
// Los ganchos corren en hilos del juego: solo dejan una nota aqui, sin esperar
// a nadie. El tick las escribe en el archivo.
enum Tipo : uint32_t { CRIMINAL_SUMA, CRIMINAL_VALOR, CRIMINAL_AVISOS, CRIMINAL_ESTADO,
                       AMOR_SUCESO, AMOR_GUION, AMOR_VALOR, AMOR_ESTADO };
struct Nota {
    Tipo tipo;
    uint32_t quien, a, b; // b: el numero, tal cual
    uint32_t desde;
    bool parado;
    bool operator==(const Nota&) const = default;
};
constexpr uint32_t kNotas = 256;
struct Hueco {
    std::atomic<uint32_t> turno{0};
    Nota nota;
};
Hueco g_notas[kNotas];
std::atomic<uint32_t> g_entra{0}, g_perdidas{0};
uint32_t g_sale = 0;

void anotar(Nota n, void* vuelta)
{
    if (!g_op.registro)
        return;
    const uint64_t v = reinterpret_cast<uint64_t>(vuelta);
    n.desde = v > g_base && v - g_base < kTamano ? static_cast<uint32_t>(v - g_base) : 0u;
    uint32_t p = g_entra.load(std::memory_order_relaxed);
    for (;;) {
        Hueco& h = g_notas[p % kNotas];
        const uint32_t t = h.turno.load(std::memory_order_acquire);
        if (t == (p / kNotas) * 2) {
            if (g_entra.compare_exchange_weak(p, p + 1, std::memory_order_relaxed)) {
                h.nota = n;
                h.turno.store(t + 1, std::memory_order_release);
                return;
            }
        } else if (static_cast<int32_t>(t - (p / kNotas) * 2) < 0) { // lleno
            g_perdidas.fetch_add(1, std::memory_order_relaxed);
            return;
        } else {
            p = g_entra.load(std::memory_order_relaxed);
        }
    }
}

// -------------------------------------------------------------- ganchos ---
// Las firmas salen del propio codigo del juego (datos-juego/).
using SumaFn = void(uint8_t* ficha, uint32_t motivo, float cantidad);
using ValorFn = void(uint32_t quien, float valor);
using EnteroFn = void(uint32_t quien, int32_t valor);
using SucesoFn = void(uint32_t motivo);
using GuionFn = void(uint32_t a, uint32_t b);
using AmorValorFn = void(int32_t valor, uint32_t motivo);
using AmorEstadoFn = void(int32_t estado);

SumaFn* o_suma;
ValorFn* o_valor;
EnteroFn *o_avisos, *o_estado;
SucesoFn* o_suceso;
GuionFn* o_guion;
AmorValorFn* o_amor_valor;
AmorEstadoFn* o_amor_estado;

#define VUELTA __builtin_return_address(0)

void al_sumar(uint8_t* ficha, uint32_t motivo, float cantidad)
{
    const bool no = g_bloquea.load();
    // La clave del personaje va 8 bytes antes de su ficha, en la misma tabla.
    anotar({CRIMINAL_SUMA, *reinterpret_cast<uint32_t*>(ficha - 8), motivo, std::bit_cast<uint32_t>(cantidad), 0, no}, VUELTA);
    if (!no)
        o_suma(ficha, motivo, cantidad);
}
void al_valor(uint32_t quien, float v)
{
    const bool no = g_bloquea.load();
    anotar({CRIMINAL_VALOR, quien, 0, std::bit_cast<uint32_t>(v), 0, no}, VUELTA);
    if (!no)
        o_valor(quien, v);
}
void al_avisos(uint32_t quien, int32_t v)
{
    const bool no = g_bloquea.load();
    anotar({CRIMINAL_AVISOS, quien, 0, static_cast<uint32_t>(v), 0, no}, VUELTA);
    if (!no)
        o_avisos(quien, v);
}
void al_estado(uint32_t quien, int32_t v)
{
    const bool no = g_bloquea.load();
    anotar({CRIMINAL_ESTADO, quien, 0, static_cast<uint32_t>(v), 0, no}, VUELTA);
    if (!no)
        o_estado(quien, v);
}
void al_suceso(uint32_t motivo)
{
    const bool no = g_bloquea.load();
    anotar({AMOR_SUCESO, 0, motivo, 0, 0, no}, VUELTA);
    if (!no)
        o_suceso(motivo);
}
void al_guion(uint32_t a, uint32_t b)
{
    const bool no = g_bloquea.load();
    anotar({AMOR_GUION, 0, a, b, 0, no}, VUELTA);
    if (!no)
        o_guion(a, b);
}
void al_amor_valor(int32_t v, uint32_t motivo)
{
    const bool no = g_bloquea.load();
    anotar({AMOR_VALOR, 0, motivo, static_cast<uint32_t>(v), 0, no}, VUELTA);
    if (!no)
        o_amor_valor(v, motivo);
}
void al_amor_estado(int32_t v)
{
    const bool no = g_bloquea.load();
    anotar({AMOR_ESTADO, 0, 0, static_cast<uint32_t>(v), 0, no}, VUELTA);
    if (!no)
        o_amor_estado(v);
}

// Direccion y primeros bytes de cada funcion, copiados de su juego.
constexpr uint8_t B_SUMA[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x58, 0x01, 0x00, 0x00};
constexpr uint8_t B_VALOR[] = {0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x20, 0xC5, 0xF8, 0x28, 0xF1, 0xE8, 0x9D, 0x70, 0x62, 0xFD};
constexpr uint8_t B_AVISOS[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xD6, 0xE8, 0x34, 0x70, 0x62, 0xFD};
constexpr uint8_t B_ESTADO[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xD6, 0xE8, 0x54, 0x70, 0x62, 0xFD};
constexpr uint8_t B_SUCESO[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xD8, 0x00, 0x00, 0x00, 0x48};
constexpr uint8_t B_GUION[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xE8, 0x00, 0x00, 0x00, 0x89};
constexpr uint8_t B_AMOR_VALOR[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xD8, 0x00, 0x00, 0x00, 0x89, 0xC8, 0x48, 0x8B, 0x0D, 0xC3, 0x9B, 0x0F};
constexpr uint8_t B_AMOR_ESTADO[] = {0x48, 0x8B, 0x05, 0x11, 0x82, 0x0F, 0x08, 0x48, 0x85, 0xC0, 0x74, 0x2B, 0x80, 0xB8, 0x90, 0x01, 0x00, 0x00, 0x00};

void escribir(const char* texto);

bool enganchar()
{
    vise_handle_t h[8]{};
    int n = 0;
    auto uno = [&]<typename F>(const char* que, uint64_t rva, F* mio, F** suyo, std::span<const uint8_t> bytes) {
        const auto r = g_host.register_hook(rva, mio, suyo, &h[n], bytes);
        if (r == VISE_OK) {
            ++n;
            return true;
        }
        char t[120];
        std::snprintf(t, sizeof(t), "could not hook %s (error %d)", que, static_cast<int>(r));
        escribir(t);
        return false;
    };
    if (uno("criminal add", 0x02848910, &al_sumar, &o_suma, B_SUMA) &&
        uno("criminal set", 0x0450FB70, &al_valor, &o_valor, B_VALOR) &&
        uno("criminal warnings", 0x0450FBE0, &al_avisos, &o_avisos, B_AVISOS) &&
        uno("criminal state", 0x0450FBC0, &al_estado, &o_estado, B_ESTADO) &&
        uno("relationship event", 0x02852070, &al_suceso, &o_suceso, B_SUCESO) &&
        uno("relationship story event", 0x02852360, &al_guion, &o_guion, B_GUION) &&
        uno("relationship set", 0x02851BD0, &al_amor_valor, &o_amor_valor, B_AMOR_VALOR) &&
        uno("relationship state", 0x02853590, &al_amor_estado, &o_amor_estado, B_AMOR_ESTADO))
        return true;
    while (n > 0) // o todas o ninguna
        (void)g_host.unregister_hook(h[--n]);
    return false;
}

// ------------------------------------------------------------- registro ---
void escribir(const char* texto)
{
    g_host.log(VISE_LOG_INFO, std::string("Honor & Relationship Lock: ") + texto);
    if (g_log == INVALID_HANDLE_VALUE)
        return;
    SYSTEMTIME s;
    GetLocalTime(&s);
    char l[320];
    const int n = std::snprintf(l, sizeof(l), "%02d:%02d:%02d  %s\r\n", s.wHour, s.wMinute, s.wSecond, texto);
    DWORD w = 0;
    if (n > 0)
        WriteFile(g_log, l, static_cast<DWORD>(std::min<int>(n, sizeof(l) - 1)), &w, nullptr);
}

Nota g_ultima{};
bool g_hay_ultima = false;
uint32_t g_repetida = 0;
double g_desde_repetida = 0;

void contar_repetidas()
{
    if (g_repetida > 0) {
        char t[80];
        std::snprintf(t, sizeof(t), "   (same again, %u times)", g_repetida);
        escribir(t);
    }
    g_repetida = 0;
    g_desde_repetida = 0;
}

void escribir_nota(const Nota& n)
{
    if (g_hay_ultima && n == g_ultima) {
        ++g_repetida;
        return;
    }
    contar_repetidas();
    g_ultima = n;
    g_hay_ultima = true;
    const char* quien = n.quien == JASON ? "Jason" : n.quien == LUCIA ? "Lucia" : "other character";
    const int entero = static_cast<int32_t>(n.b);
    char q[140];
    switch (n.tipo) {
    case CRIMINAL_SUMA:
        std::snprintf(q, sizeof(q), "%s criminal profile, add %+.2f (reason %08X)", quien, double(std::bit_cast<float>(n.b)), n.a);
        break;
    case CRIMINAL_VALOR:
        std::snprintf(q, sizeof(q), "%s criminal profile, set %.2f", quien, double(std::bit_cast<float>(n.b)));
        break;
    case CRIMINAL_AVISOS: std::snprintf(q, sizeof(q), "%s criminal profile, set warnings %d", quien, entero); break;
    case CRIMINAL_ESTADO: std::snprintf(q, sizeof(q), "%s criminal profile, set state %08X", quien, n.b); break;
    case AMOR_SUCESO: std::snprintf(q, sizeof(q), "relationship event (reason %08X)", n.a); break;
    case AMOR_GUION: std::snprintf(q, sizeof(q), "relationship story event (%08X, %08X)", n.a, n.b); break;
    case AMOR_VALOR: std::snprintf(q, sizeof(q), "relationship, set %d (reason %08X)", entero, n.a); break;
    default: std::snprintf(q, sizeof(q), "relationship, set state %d", entero); break;
    }
    char t[240];
    std::snprintf(t, sizeof(t), "%s: %s, from %08X", n.parado ? "BLOCKED" : "allowed", q, n.desde);
    escribir(t);
}

void vaciar_notas(double dt)
{
    for (int i = 0; i < 64; ++i) {
        Hueco& h = g_notas[g_sale % kNotas];
        const uint32_t t = (g_sale / kNotas) * 2 + 1;
        if (h.turno.load(std::memory_order_acquire) != t)
            break;
        const Nota n = h.nota;
        h.turno.store(t + 1, std::memory_order_release);
        ++g_sale;
        escribir_nota(n);
    }
    if (g_repetida > 0 && (g_desde_repetida += dt) > 5)
        contar_repetidas();
    if (const uint32_t p = g_perdidas.exchange(0)) {
        char t[80];
        std::snprintf(t, sizeof(t), "   (%u changes not logged)", p);
        escribir(t);
    }
}

// --------------------------------------------------------------- juego ---
bool llamar(uint64_t hash, vise::NativeCall& c) { return g_host.invoke_native(hash, c) == VISE_OK; }

bool jugando()
{
    vise::NativeCall c, q;
    if (!llamar(N_CARGANDO, c) || c.return_bool() || !llamar(N_QUIEN, q))
        return false;
    return q.return_u32() == JASON || q.return_u32() == LUCIA;
}

bool en_mision() // si no se puede saber, se sigue como fuera de una mision
{
    static bool avisado = false;
    vise::NativeCall m;
    if (llamar(N_MISION, m))
        return m.return_bool();
    if (!avisado)
        escribir("cannot tell if a mission is active; it will not pause in missions");
    avisado = true;
    return false;
}

float cifra(uint32_t clave) // NAN: no hay dato
{
    vise::NativeCall n, v;
    if (clave == 0)
        return llamar(N_VALOR_AMOR, v) ? v.return_f32() : NAN;
    n.push_u32(clave);
    v.push_u32(clave);
    if (!llamar(N_NIVEL_CRIMINAL, n) || n.return_i32() == 6 || !llamar(N_VALOR_CRIMINAL, v))
        return NAN;
    return v.return_f32();
}

// --------------------------------------------------------------- aviso ---
// El tick lo prepara; lo dibuja otro hilo, que solo lee esto.
enum Estado : int { DESACTIVADO, ACTIVADO, PAUSA, ESPERA, NO_VA, AYUDA };
std::atomic<float> g_queda{0}, g_cifras[3]{};
std::atomic<int> g_aviso{DESACTIVADO};

void leer_cifras(bool lista)
{
    constexpr uint32_t k[] = {JASON, LUCIA, 0};
    for (int i = 0; i < 3; ++i)
        g_cifras[i] = lista ? cifra(k[i]) : NAN;
}

void avisar(Estado e, bool lista)
{
    leer_cifras(lista);
    g_aviso = e;
    g_queda = g_op.segundos;
}

struct Color {
    float r, g, b;
};
constexpr Color BLANCO{1, 1, 1}, VERDE{115 / 255.f, 210 / 255.f, 135 / 255.f}, ROJO{235 / 255.f, 95 / 255.f, 90 / 255.f};
// Jason azul, Lucia amarillo, amor rosa.
constexpr Color COLORES[] = {{95 / 255.f, 180 / 255.f, 1}, {1, 205 / 255.f, 70 / 255.f}, {1, 120 / 255.f, 185 / 255.f}};

struct Textos {
    const char *titulo, *si, *no, *pausa, *espera, *no_va, *relacion, *ayuda1, *ayuda2;
};
constexpr Textos ES{"Perfiles", "BLOQUEADOS", "SIN BLOQUEAR", "EN PAUSA (misión)", "Espera a estar jugando", "No disponible", "Relación",
                    "Mantén %s para bloquear tus perfiles", "Toca %s para verlos"};
constexpr Textos EN{"Profiles", "LOCKED", "UNLOCKED", "PAUSED (mission)", "Wait until you are playing", "Not available", "Relationship",
                    "Hold %s to lock your profiles", "Tap %s to see them"};

void VISE_CALL al_dibujar(void*, const vise_draw_api_v1* d)
{
    const float queda = g_queda;
    if (queda <= 0 || !d || d->size < offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*))
        return;
    const Textos& tx = g_op.espanol ? ES : EN;
    const float a = std::min(1.0f, queda / 0.4f), s = d->viewport_height / 1080.0f;
    const float letra = 14.0f * s, chica = 13.0f * s, grande = 17.0f * s;
    auto mide = [&](std::string_view t, float px) {
        float w = 0, h = 0;
        d->measure_text_px(d->ctx, vise::view(t), px, VISE_TEXT_WEIGHT_BOLD, &w, &h);
        return w;
    };
    auto texto = [&](std::string_view t, float x, float centro, float px, Color k) {
        float w = 0, h = 0;
        d->measure_text_px(d->ctx, vise::view(t), px, VISE_TEXT_WEIGHT_BOLD, &w, &h);
        d->draw_text_px(d->ctx, x, centro - h / 2, vise::view(t), px, VISE_TEXT_WEIGHT_BOLD, k.r, k.g, k.b, a, VISE_TEXT_ALIGN_LEFT);
    };
    auto caja = [&](float ancho, float alto, Color c) {
        const float x = (d->viewport_width - ancho) / 2, y = 16 * s;
        d->draw_rect(d->ctx, x, y, ancho, alto, 14 / 255.f, 15 / 255.f, 18 / 255.f, 0.85f * a, 0);
        d->draw_rect(d->ctx, x, y, 4 * s, alto, c.r, c.g, c.b, a, 0);
        return x;
    };
    const int e = g_aviso;
    if (e == AYUDA) {
        char t1[96], t2[96];
        std::snprintf(t1, sizeof(t1), tx.ayuda1, g_op.nombre_tecla.c_str());
        std::snprintf(t2, sizeof(t2), tx.ayuda2, g_op.nombre_tecla.c_str());
        const float x = caja(std::max(mide(t1, letra), mide(t2, chica)) + 32 * s, 50 * s, VERDE);
        texto(t1, x + 18 * s, 31 * s, letra, BLANCO);
        texto(t2, x + 18 * s, 51 * s, chica, {0.75f, 0.76f, 0.8f});
        return;
    }
    const std::string_view titulo = tx.titulo,
                           estado = e == ACTIVADO ? tx.si : e == DESACTIVADO ? tx.no : e == PAUSA ? tx.pausa : e == ESPERA ? tx.espera : tx.no_va;
    const Color c = e == ACTIVADO ? VERDE : e == PAUSA || e == ESPERA ? BLANCO : ROJO;
    const float w1 = mide(titulo, letra), cabeza = w1 + 8 * s + mide(estado, letra);
    // Cada cifra con su nombre delante, las tres en una fila.
    const char* nombres[] = {"Jason", "Lucia", tx.relacion};
    char cifras[3][24];
    float fila = 0, an[3]{}, av[3]{};
    const float hueco = 6 * s, entre = 20 * s;
    if (g_op.numeros) {
        for (int i = 0; i < 3; ++i) {
            const float v = g_cifras[i];
            std::snprintf(cifras[i], sizeof(cifras[i]), "--");
            if (std::isfinite(v))
                std::snprintf(cifras[i], sizeof(cifras[i]), std::fabs(v - std::round(v)) < 0.005f ? "%.0f" : "%.2f", double(v));
            an[i] = mide(nombres[i], chica);
            av[i] = mide(cifras[i], grande);
            fila += an[i] + hueco + av[i] + (i ? entre : 0);
        }
    }
    const float dentro = std::max(cabeza, fila), x = caja(dentro + 32 * s, (g_op.numeros ? 50 : 30) * s, c);
    float px = x + 18 * s + (dentro - cabeza) / 2;
    texto(titulo, px, 31 * s, letra, BLANCO);
    texto(estado, px + w1 + 8 * s, 31 * s, letra, c);
    if (!g_op.numeros)
        return;
    px = x + 18 * s + (dentro - fila) / 2;
    for (int i = 0; i < 3; ++i) {
        texto(nombres[i], px, 51 * s, chica, COLORES[i]);
        texto(cifras[i], px + an[i] + hueco, 51 * s, grande, COLORES[i]);
        px += an[i] + hueco + av[i] + entre;
    }
}

// --------------------------------------------------------------- tecla ---
#ifdef PRUEBA
extern "C" {
__declspec(dllexport) int prueba_tecla = 0;
}
bool tecla_abajo() { return prueba_tecla != 0; }
#else
bool tecla_abajo()
{
    DWORD dueno = 0;
    const HWND v = GetForegroundWindow();
    if (!v || !GetWindowThreadProcessId(v, &dueno) || dueno != GetCurrentProcessId())
        return false; // estas en otra ventana
    return (GetAsyncKeyState(g_op.tecla) & 0x8000) != 0;
}
#endif

double g_pulsada = 0, g_calma = 0, g_refresco = 0;
bool g_hecho = false, g_mision = false;
double g_sin_mision = 1e9; // segundos desde que acabo la ultima

Estado estado_actual() { return !g_listo ? NO_VA : !g_activo ? DESACTIVADO : g_sin_mision < g_op.tras_mision ? PAUSA : ACTIVADO; }

void cambiar(bool lista)
{
    if (!g_listo || (!g_activo && !lista)) {
        avisar(g_listo ? ESPERA : NO_VA, lista);
        return;
    }
    g_activo = !g_activo;
    g_calma = CALMA; // lo ha pedido jugando: vale desde ya
    avisar(estado_actual(), lista);
    char t[120];
    std::snprintf(t, sizeof(t), "%s  (Jason %.2f, Lucia %.2f, relationship %.0f)", g_activo ? "LOCKED" : "UNLOCKED",
                  double(g_cifras[0]), double(g_cifras[1]), double(g_cifras[2]));
    escribir(t);
}

void VISE_CALL al_tick(void*, double dt)
{
    const bool lista = jugando();
    g_calma = lista ? g_calma + dt : 0;
    if (const bool m = g_op.misiones && en_mision(); m != g_mision) {
        g_mision = m;
        escribir(m ? "mission started" : "mission ended");
    }
    g_sin_mision = g_mision ? 0 : std::min(1e9, g_sin_mision + dt);
    if (tecla_abajo()) {
        g_pulsada += dt;
        if (g_pulsada >= g_op.mantener && !g_hecho) {
            g_hecho = true;
            cambiar(lista);
        }
    } else {
        if (g_pulsada > 0 && !g_hecho)
            avisar(estado_actual(), lista);
        g_pulsada = 0;
        g_hecho = false;
    }
    const bool bloquea = g_activo && lista && g_calma >= CALMA && g_sin_mision >= g_op.tras_mision;
    if (bloquea != g_bloquea.load()) {
        g_bloquea = bloquea;
        escribir(bloquea ? "blocking changes" : "not blocking");
    }

    if (g_calma >= 4) { // ya se esta jugando
        if (g_op.empezar && g_listo && !g_activo)
            cambiar(lista);
        g_op.empezar = false;
        if (g_op.ayuda && g_listo && g_queda <= 0) {
            g_op.ayuda = false;
            g_aviso = AYUDA;
            g_queda = 12.0f;
            WritePrivateProfileStringW(L"HonorRelationshipLock", L"show_help", L"0", g_ini.c_str());
        }
    }

    if (const float q = g_queda; q > 0) {
        g_queda = std::max(0.0f, q - static_cast<float>(dt));
        if ((g_refresco += dt) >= 0.1) {
            g_refresco = 0;
            leer_cifras(lista);
        }
    }
    vaciar_notas(dt);
}

std::wstring carpeta_mods()
{
    HMODULE yo = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&carpeta_mods), &yo);
    wchar_t r[2048];
    const DWORD n = GetModuleFileNameW(yo, r, 2048);
    std::wstring s(r, n < 2048 ? n : 0);
    for (int i = 0; i < 2; ++i) { // quita el archivo y "\plugins"
        const size_t p = s.find_last_of(L"\\/");
        if (p == std::wstring::npos)
            return {};
        s.resize(p);
    }
    return s + L"\\";
}

// Hay dos ediciones; solo cambia el idioma de partida. -DEDICION_ES: la espanola.
#ifdef EDICION_ES
constexpr bool ES_DE_PARTIDA = true;
constexpr char INI[] =
    "; HONOR & RELATIONSHIP LOCK - opciones\r\n"
    "; Cierra el juego, cambia un valor, guarda y vuelve a abrir el juego.\r\n"
    "[HonorRelationshipLock]\r\n"
    "\r\n"
    "; Tecla: una letra, un numero, F1-F12, HOME, END, INSERT, DELETE, PAGEUP o PAGEDOWN\r\n"
    "key=O\r\n"
    "; Segundos que hay que mantenerla\r\n"
    "hold_seconds=1\r\n"
    "; Segundos que se ve el aviso\r\n"
    "notice_seconds=5\r\n"
    "; Ver las tres cifras, 1 si, 0 no\r\n"
    "show_numbers=1\r\n"
    "; Idioma: es o en\r\n"
    "language=es\r\n"
    "; Apartarse en las misiones, 1 si, 0 no\r\n"
    "pause_in_missions=1\r\n"
    "; Segundos tras una mision hasta volver a bloquear\r\n"
    "seconds_after_mission=10\r\n"
    "; Bloquear solo al empezar a jugar, 1 si, 0 no\r\n"
    "start_locked=0\r\n"
    "; Volver a ver la ayuda inicial, 1 si, 0 no\r\n"
    "show_help=1\r\n"
    "; Apuntar cada cambio en HonorRelationshipLock.log, 1 si, 0 no\r\n"
    "log=0\r\n";
#else
constexpr bool ES_DE_PARTIDA = false;
constexpr char INI[] =
    "; HONOR & RELATIONSHIP LOCK - options\r\n"
    "; Close the game, change a value, save, and open the game again.\r\n"
    "[HonorRelationshipLock]\r\n"
    "\r\n"
    "; Key: a letter, a number, F1-F12, HOME, END, INSERT, DELETE, PAGEUP or PAGEDOWN\r\n"
    "key=O\r\n"
    "; Seconds to hold it\r\n"
    "hold_seconds=1\r\n"
    "; Seconds the notice stays\r\n"
    "notice_seconds=5\r\n"
    "; Show the three values, 1 yes, 0 no\r\n"
    "show_numbers=1\r\n"
    "; Language: en or es\r\n"
    "language=en\r\n"
    "; Step aside during missions, 1 yes, 0 no\r\n"
    "pause_in_missions=1\r\n"
    "; Seconds after a mission before it locks again\r\n"
    "seconds_after_mission=10\r\n"
    "; Lock by itself when you start playing, 1 yes, 0 no\r\n"
    "start_locked=0\r\n"
    "; Show the first-time help again, 1 yes, 0 no\r\n"
    "show_help=1\r\n"
    "; Write every change to HonorRelationshipLock.log, 1 yes, 0 no\r\n"
    "log=0\r\n";
#endif

std::string leer_ini(const wchar_t* clave)
{
    wchar_t v[64]{};
    GetPrivateProfileStringW(L"HonorRelationshipLock", clave, L"", v, 64, g_ini.c_str());
    std::string t;
    for (const wchar_t* p = v; *p && *p != L';' && *p != L' ' && *p != L'\t'; ++p)
        t += *p < 128 ? static_cast<char>(*p >= L'a' && *p <= L'z' ? *p - 32 : *p) : '?';
    return t;
}

double numero(const wchar_t* clave, double si_no, double min, double max)
{
    std::string t = leer_ini(clave);
    std::replace(t.begin(), t.end(), ',', '.');
    char* fin = nullptr;
    const double v = std::strtod(t.c_str(), &fin);
    return fin == t.c_str() || *fin || !std::isfinite(v) ? si_no : std::clamp(v, min, max);
}

int codigo_tecla(const std::string& t)
{
    if (t.size() == 1 && ((t[0] >= 'A' && t[0] <= 'Z') || (t[0] >= '0' && t[0] <= '9')))
        return t[0];
    if (t.size() >= 2 && t.size() <= 3 && t[0] == 'F') {
        const int n = std::atoi(t.c_str() + 1);
        if (n >= 1 && n <= 12 && t == "F" + std::to_string(n))
            return VK_F1 + n - 1;
    }
    constexpr struct { const char* n; int vk; } k[] = {{"HOME", VK_HOME}, {"END", VK_END}, {"INSERT", VK_INSERT},
        {"DELETE", VK_DELETE}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}};
    for (const auto& x : k)
        if (t == x.n)
            return x.vk;
    return 0;
}

void leer_opciones(const std::wstring& carpeta)
{
    g_ini = carpeta + L"HonorRelationshipLock.ini";
    // CREATE_NEW: nunca se pisa un archivo que ya existe.
    const HANDLE f = CreateFileW(g_ini.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(f, INI, sizeof(INI) - 1, &w, nullptr);
        CloseHandle(f);
    }
    const std::string k = leer_ini(L"key");
    if (const int vk = codigo_tecla(k)) {
        g_op.tecla = vk;
        g_op.nombre_tecla = k;
    } else if (!k.empty()) {
        escribir("the key in HonorRelationshipLock.ini is not valid; using O");
    }
    g_op.mantener = numero(L"hold_seconds", 1, 0.2, 5);
    g_op.segundos = static_cast<float>(numero(L"notice_seconds", 5, 1, 30));
    g_op.numeros = numero(L"show_numbers", 1, 0, 1) != 0;
    g_op.misiones = numero(L"pause_in_missions", 1, 0, 1) != 0;
    g_op.tras_mision = numero(L"seconds_after_mission", 10, 0, 600);
    g_op.empezar = numero(L"start_locked", 0, 0, 1) != 0;
    g_op.ayuda = numero(L"show_help", 1, 0, 1) != 0;
    g_op.registro = numero(L"log", 0, 0, 1) != 0;
    const std::string l = leer_ini(L"language");
    g_op.espanol = l == "ES" || (l != "EN" && ES_DE_PARTIDA);
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto r = api.check(); r != VISE_OK)
        return r;
    if (g_host)
        return VISE_ERR_ALREADY_REGISTERED;
    if (const auto r = vise::fill_info(info, "honor-relationship-lock", "1.0.0", "wilidretsi"); r != VISE_OK)
        return r;
    g_host = api;

    vise_target_image_info_v1 img{};
    img.size = sizeof(img);
    if (api.target_image(&img) != VISE_OK || vise::view(img.build) != "1.0.2.1" || img.coff_timestamp != kFecha ||
        img.image_size != kTamano) {
        escribir("this is not game build 1.0.2.1; the mod stays off");
        return VISE_OK;
    }
    g_base = img.base_address;
    if (const std::wstring c = carpeta_mods(); !c.empty()) {
        leer_opciones(c);
        if (g_op.registro)
            g_log = CreateFileW((c + L"HonorRelationshipLock.log").c_str(), FILE_APPEND_DATA,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    g_listo = enganchar();
    (void)api.register_hud(&al_dibujar, nullptr, &g_hud);
    (void)api.register_tick(&al_tick, nullptr, &g_tick);
    escribir(g_listo ? "ready" : "not available: nothing is blocked");
    return VISE_OK;
}

// VISE quita los ganchos antes de llamar aqui y no descarga este modulo.
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    if (g_host.get() != host)
        return;
    g_bloquea = false;
    if (vise_handle_valid(g_hud))
        (void)g_host.unregister_hud(g_hud);
    if (vise_handle_valid(g_tick))
        (void)g_host.unregister_tick(g_tick);
    g_hud = g_tick = {};
    if (g_log != INVALID_HANDLE_VALUE)
        CloseHandle(g_log);
    g_log = INVALID_HANDLE_VALUE;
    g_host = vise::Host();
}
