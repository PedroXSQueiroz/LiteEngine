// IMPORTANTE: Definir NOMINMAX antes de qualquer include
#define NOMINMAX

#include <CEF/ui/CEF_Filament_UIRendererThreaded.h>
#include <CEF/ui/elements/CEF_UIElements.h>
#include <CEF/CEF_UIApp.h>

#include <fstream>
#include <iostream>
#include <filament/TextureSampler.h>
#include <filament/Viewport.h>
#include <math/vec3.h>
#include <math/vec2.h>
// Filament macros collide with nlohmann/json internals
#undef assert_invariant
#undef UTILS_VERY_LIKELY
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace lite {

CEF_Filament_UIRendererThreaded::CEF_Filament_UIRendererThreaded(uint32_t width, uint32_t height)
    : UIThread("ui"), m_width(width), m_height(height)
{
    // [D44, D45; DV-47] O pool de frames do OnPaint; os pixels se ajustam a
    // cada pintura.
    for (auto& frame : m_framePool) {
        frame = std::make_shared<UISurface::Frame>();
    }

    m_lastJsCallTime = std::chrono::steady_clock::now();
}

CEF_Filament_UIRendererThreaded::~CEF_Filament_UIRendererThreaded() {
    stop();
}

bool CEF_Filament_UIRendererThreaded::start() {
    
    // std::string initialUrl = "file:///D:/Workspace/LiteEngine/CEF/ui/resources/index.html";
    std::string initialUrl = "file:///D:/Workspace/LiteEngine/CEF/ui/resources/cef-ui/dist/index.html";
    
    std::cout << "[UIRendererThreaded] Starting..." << std::endl;

    // [D65; DV-45] O ui_ready dispara as tarefas de setup da UIThread, fora da bombada.
    this->cef_events.emplace("ui_ready", [this](int /*uiElementId*/){
        this->onUIReady();
    });

    // Recursos Filament da UI não são desta classe: são do UISurface, criado na
    // render thread (D44).

    // [DV-45] O launch não espera: o browser nasce na primeira bombada, e as
    // tarefas de setup rodam no ui_ready (D65).
    m_initialUrl = initialUrl;
    m_running = true;
    m_cefThread = std::thread(&CEF_Filament_UIRendererThreaded::cefThreadFunc, this);

    std::cout << "[UIRendererThreaded] Launched" << std::endl;
    return true;
}

bool CEF_Filament_UIRendererThreaded::stop() {
    if (!m_running) return false;

    std::cout << "[UIRendererThreaded] Stopping..." << std::endl;

    // [D54; DV-45] A descida: a última bombada, na TID_UI, faz o flush final,
    // quebra as promises e fecha o browser; a m_cefThread espera o fechamento e
    // chama o CefShutdown.
    requestStop();
    m_running = false;

    if (m_cefThread.joinable()) {
        m_cefThread.join();
    }

    std::cout << "[UIRendererThreaded] Stopped" << std::endl;

    return true;
}

// [§3.14; DV-45] A m_cefThread só faz o CefInitialize e o CefShutdown, que
// precisa rodar na mesma thread do CefInitialize.
void CEF_Filament_UIRendererThreaded::cefThreadFunc() {
    std::cout << "[CEF Thread] Starting..." << std::endl;

    CefMainArgs mainArgs;
    CefSettings settings;
    settings.windowless_rendering_enabled = true;
    settings.no_sandbox = true;
    settings.multi_threaded_message_loop = true;

    CefRefPtr<CEF_UIApp> app = new CEF_UIApp();
    if (!CefInitialize(mainArgs, settings, app.get(), nullptr)) {
        std::cerr << "[CEF Thread] CefInitialize failed!" << std::endl;
        m_running = false;
        return;
    }

    std::cout << "[CEF Thread] CEF initialized, scheduling the first pump..." << std::endl;

    // [§3.3, D55] A primeira bombada, na TID_UI. Ela cria o browser
    // (firstPump), e as seguintes se reagendam por lá.
    CefPostTask(TID_UI, new PumpTask(this));

    // Com multi_threaded_message_loop = true, aguardar sinal de parada
    while (m_running) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    std::cout << "[CEF Thread] Stopping, waiting for the browser to close..." << std::endl;

    // A última bombada fecha o browser na TID_UI; aqui só se espera o OnBeforeClose.
    int attempts = 0;
    while (!m_browserClosed && attempts < 50) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        attempts++;
    }

    if (!m_browserClosed) {
        std::cerr << "[CEF Thread] Browser close timeout" << std::endl;
    }

    std::cout << "[CEF Thread] Shutting down CEF..." << std::endl;
    CefShutdown();
    std::cout << "[CEF Thread] Shutdown complete" << std::endl;
}

void CEF_Filament_UIRendererThreaded::schedulePump() {
    // [§3.3, D55] A próxima bombada, na TID_UI.
    CefPostDelayedTask(TID_UI, new PumpTask(this), PUMP_DELAY_MS);
}

void CEF_Filament_UIRendererThreaded::firstPump() {
    // [§3.14; DV-45] O browser nasce na primeira bombada, já na TID_UI.
    std::cout << "[CEF] First pump, creating browser..." << std::endl;

    CefWindowInfo windowInfo;
    windowInfo.SetAsWindowless(nullptr);

    CefBrowserSettings browserSettings;
    browserSettings.background_color = CefColorSetARGB(0, 0, 0, 0);

    std::string url = m_initialUrl.empty() ? "about:blank" : m_initialUrl;

    bool created = CefBrowserHost::CreateBrowser(
        windowInfo, this, url, browserSettings, nullptr, nullptr);

    if (!created) {
        std::cerr << "[CEF] Browser creation request failed!" << std::endl;
        m_browserClosed = true;   // nada a fechar na descida
    }
}

void CEF_Filament_UIRendererThreaded::cleanup() {
    // [D54; DV-45] Na última bombada, na TID_UI: fecha o browser (a m_cefThread
    // espera o OnBeforeClose para chamar o CefShutdown) e solta a cópia do
    // UISurface.
    if (m_browser) {
        m_browser->GetHost()->CloseBrowser(true);
    } else {
        m_browserClosed = true;
    }
    m_uiSurface.reset();
}

// CefLifeSpanHandler
void CEF_Filament_UIRendererThreaded::OnAfterCreated(CefRefPtr<CefBrowser> browser) {
    std::cout << "[CEF] OnAfterCreated - Browser ready" << std::endl;
    m_browser = browser;

    // Create MessageRouter browser side
    CefMessageRouterConfig config;
    m_messageRouter = CefMessageRouterBrowserSide::Create(config);
    m_messageRouter->AddHandler(this, false);
}

void CEF_Filament_UIRendererThreaded::OnBeforeClose(CefRefPtr<CefBrowser> browser) {
    std::cout << "[CEF] OnBeforeClose" << std::endl;
    if (m_messageRouter) {
        m_messageRouter->OnBeforeClose(browser);
    }
    m_browserClosed = true;
    m_browser = nullptr;
}

// CefDisplayHandler
bool CEF_Filament_UIRendererThreaded::OnConsoleMessage(CefRefPtr<CefBrowser> browser,
                                                        cef_log_severity_t level,
                                                        const CefString& message,
                                                        const CefString& source,
                                                        int line) {
    const char* levelStr = "INFO";
    if (level == LOGSEVERITY_WARNING) levelStr = "WARN";
    else if (level >= LOGSEVERITY_ERROR) levelStr = "ERROR";

    std::cout << "[CEF JS " << levelStr << "] " << message.ToString()
              << " (" << source.ToString() << ":" << line << ")" << std::endl;
    return false;
}

// CefLoadHandler
void CEF_Filament_UIRendererThreaded::OnLoadEnd(CefRefPtr<CefBrowser> browser,
                                                  CefRefPtr<CefFrame> frame,
                                                  int httpStatusCode) {
    if (frame->IsMain()) {
        std::cout << "[CEF] Page loaded (status: " << httpStatusCode << ")" << std::endl;
        m_pageLoaded = true;
    }
}

// ========== OTIMIZACAO 4: Conversao BGRA->RGBA otimizada ==========
void CEF_Filament_UIRendererThreaded::convertBGRAtoRGBA(const uint8_t* src, uint8_t* dst, size_t pixelCount) {
    // Processar 4 pixels por vez (16 bytes) quando possivel
    size_t i = 0;

    // Processar em blocos de 4 pixels
    size_t blockCount = pixelCount / 4;
    for (size_t block = 0; block < blockCount; ++block) {
        size_t base = block * 16;

        // Pixel 0
        dst[base + 0] = src[base + 2];  // R
        dst[base + 1] = src[base + 1];  // G
        dst[base + 2] = src[base + 0];  // B
        dst[base + 3] = src[base + 3];  // A

        // Pixel 1
        dst[base + 4] = src[base + 6];
        dst[base + 5] = src[base + 5];
        dst[base + 6] = src[base + 4];
        dst[base + 7] = src[base + 7];

        // Pixel 2
        dst[base + 8] = src[base + 10];
        dst[base + 9] = src[base + 9];
        dst[base + 10] = src[base + 8];
        dst[base + 11] = src[base + 11];

        // Pixel 3
        dst[base + 12] = src[base + 14];
        dst[base + 13] = src[base + 13];
        dst[base + 14] = src[base + 12];
        dst[base + 15] = src[base + 15];

        i += 4;
    }

    // Processar pixels restantes
    for (; i < pixelCount; ++i) {
        size_t idx = i * 4;
        dst[idx + 0] = src[idx + 2];  // R
        dst[idx + 1] = src[idx + 1];  // G
        dst[idx + 2] = src[idx + 0];  // B
        dst[idx + 3] = src[idx + 3];  // A
    }
}

// CefClient - MessageRouter IPC
bool CEF_Filament_UIRendererThreaded::OnProcessMessageReceived(
    CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame,
    CefProcessId source_process,
    CefRefPtr<CefProcessMessage> message) {
    if (m_messageRouter) {
        return m_messageRouter->OnProcessMessageReceived(browser, frame, source_process, message);
    }
    return false;
}

// CefMessageRouterBrowserSide::Handler
bool CEF_Filament_UIRendererThreaded::OnQuery(
    CefRefPtr<CefBrowser> browser,
    CefRefPtr<CefFrame> frame,
    int64_t query_id,
    const CefString& request,
    bool persistent,
    CefRefPtr<CefMessageRouterBrowserSide::Callback> callback) {

    std::string req = request.ToString();
    std::cout << "[CEF Query] " << req << std::endl;

    auto jsonRequest = json::parse(req);

    if(jsonRequest["event"] == "ui_ready")
    {
        this->cef_events["ui_ready"](-1);
    }

    if(     jsonRequest.contains("id")
        &&  jsonRequest.contains("type")
        &&  this->m_uiElements.contains(jsonRequest["id"])){
        std::string value = jsonRequest.contains("value") ? jsonRequest["value"].get<std::string>() : "";
        this->m_uiElements.at(jsonRequest["id"]).invokeEvents<UIRenderer<filament::Renderer>>(jsonRequest["type"], value);
    }
    
    // TODO: Parse request JSON and handle actions
    callback->Success("ok");
    return true;
}

// [D44, D45; DV-47] OnPaint, na TID_UI: frame do pool → cópia do UISurface →
// commitAsync.
void CEF_Filament_UIRendererThreaded::OnPaint(CefRefPtr<CefBrowser> browser,
                                  PaintElementType type,
                                  const RectList& dirtyRects,
                                  const void* buffer,
                                  int width, int height) {
    if (width != (int)m_width.load() || height != (int)m_height.load()) {
        return;
    }

    // [D65] Antes das tarefas de setup do ui_ready não há cópia: nada a comitar.
    if (!m_uiSurface) return;

    // Um frame livre: só o pool o referencia.
    std::shared_ptr<UISurface::Frame> frame;
    for (const std::shared_ptr<UISurface::Frame>& candidate : m_framePool) {
        if (candidate.use_count() == 1) {
            frame = candidate;
            break;
        }
    }

    // [DV-47] Pedro: "2, descarta e repinta". Com todos os frames presos no
    // renderer, a pintura é descartada e o CEF pinta de novo, para a última
    // mudança não se perder.
    if (!frame) {
        if (m_browser) m_browser->GetHost()->Invalidate(PET_VIEW);
        return;
    }

    // Conversao BGRA->RGBA direto no frame.
    const size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    frame->pixels.resize(pixelCount * 4);
    frame->width = static_cast<uint32_t>(width);
    frame->height = static_cast<uint32_t>(height);
    convertBGRAtoRGBA(static_cast<const uint8_t*>(buffer), frame->pixels.data(), pixelCount);

    // O comando leva uma cópia própria (D13), que segura o frame até o renderer
    // soltá-lo. A cópia daqui o solta logo, para ele voltar livre ao pool.
    m_uiSurface->setFrame(frame);
    m_uiSurface->commitAsync();
    m_uiSurface->setFrame(nullptr);
}

void CEF_Filament_UIRendererThreaded::loadUrl(const std::string& url) {
    if (m_browser) {
        m_browser->GetMainFrame()->LoadURL(url);
    }
}

void CEF_Filament_UIRendererThreaded::loadHtml(const std::string& html) {
    if (m_browser) {
        m_browser->GetMainFrame()->LoadURL("data:text/html;charset=utf-8," + html);
    }
}

void CEF_Filament_UIRendererThreaded::executeJavaScript(const std::string& code) {
    if (m_browser && m_browser->GetMainFrame()) {
        m_browser->GetMainFrame()->ExecuteJavaScript(code, "", 0);
    }
}

// ========== OTIMIZACAO 3: executeJavaScript com throttle ==========
void CEF_Filament_UIRendererThreaded::executeJavaScriptThrottled(const std::string& code, uint32_t minIntervalMs) {
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastJsCallTime).count();

    if (elapsed >= minIntervalMs) {
        executeJavaScript(code);
        m_lastJsCallTime = now;
    }
}

void CEF_Filament_UIRendererThreaded::resize(uint32_t width, uint32_t height) {
    m_width = width;
    m_height = height;

    // [D44, D45; DV-47] Os frames do pool se ajustam no OnPaint; textura e
    // viewport da UI são do UISurface (renderer).

    if (m_browser) {
        m_browser->GetHost()->WasResized();
    }
}

void CEF_Filament_UIRendererThreaded::GetViewRect(CefRefPtr<CefBrowser> browser, CefRect& rect) {
    rect = CefRect(0, 0, m_width, m_height);
}

void CEF_Filament_UIRendererThreaded::processModifiers(int32_t modifier, lite::InputEvent event,  std::initializer_list<INPUT_KEYS> keys)
{
    auto extractKeyModifier = [](std::initializer_list<INPUT_KEYS> inputedKeys, lite::InputEvent currentEvent){
        
        for(INPUT_KEYS currentKey : inputedKeys)
        {
            if(currentEvent.keys.contains(currentKey))
            {
                return currentEvent.keys.at(currentKey);
            }
        }

        return INPUT_KEY_STATES::NONE;
    };
    
    INPUT_KEY_STATES modifierKeyState = extractKeyModifier(keys, event);

    if (modifierKeyState == INPUT_KEY_STATES::DOWN || modifierKeyState == INPUT_KEY_STATES::PRESSED)
    {
        this->m_currentModifiers |= modifier;
    }
    else if (modifierKeyState == INPUT_KEY_STATES::UP)
    {
        this->m_currentModifiers &= ~modifier;
    }
    // NONE = tecla ausente neste frame, manter estado anterior
    
}

void CEF_Filament_UIRendererThreaded::sendInputEvent(const InputEvent& event) {
    if (!m_browser) return;
    auto host = m_browser->GetHost();

    // Mouse position
    auto mouseIt = event.analogs.find(INPUT_ANALOGS::MOUSE);
    int mouseX = 0, mouseY = 0;
    if (mouseIt != event.analogs.end()) {
        mouseX = static_cast<int>(mouseIt->second.x);
        mouseY = static_cast<int>(mouseIt->second.y);

        CefMouseEvent cefEvent;
        cefEvent.x = mouseX;
        cefEvent.y = mouseY;
        // Os botões pressionados vão junto: sem eles o Chromium não arrasta (ex.: a barra de rolagem)
        cefEvent.modifiers = m_currentModifiers;
        host->SendMouseMoveEvent(cefEvent, false);
    }

    // Mouse wheel
    auto wheelIt = event.analogs.find(INPUT_ANALOGS::MOUSE_WHEEL);
    if (wheelIt != event.analogs.end()) {
        CefMouseEvent cefEvent;
        cefEvent.x = mouseX;
        cefEvent.y = mouseY;
        cefEvent.modifiers = m_currentModifiers;
        // O analog vem em cliques da roda; a CEF espera pixels. 120 por clique é o
        // WHEEL_DELTA do Windows, que o Chromium trata como um passo de rolagem.
        host->SendMouseWheelEvent(cefEvent,
            static_cast<int>(wheelIt->second.x * 120.0f),
            static_cast<int>(wheelIt->second.y * 120.0f));
    }

    // Calcular modifiers a partir do mapa de keys
    // uint32_t modifiers = 0;
    // if (event.keys.contains(INPUT_KEYS::KEY_LSHIFT) || event.keys.contains(INPUT_KEYS::KEY_RSHIFT))
    // {
    //     bool addModifier = (    ( event.keys.contains(INPUT_KEYS::KEY_LSHIFT) && event.keys.at(INPUT_KEYS::KEY_LSHIFT) == INPUT_KEY_STATES::DOWN ) 
    //                         &&  ( event.keys.contains(INPUT_KEYS::KEY_RSHIFT) && event.keys.at(INPUT_KEYS::KEY_RSHIFT) == INPUT_KEY_STATES::DOWN ) 
    //                         );
        
    //     if(addModifier)
    //         this->m_currentModifiers |= EVENTFLAG_SHIFT_DOWN;
    //     else
    //         this->m_currentModifiers &= ~EVENTFLAG_SHIFT_DOWN;
    // }

    processModifiers(EVENTFLAG_SHIFT_DOWN, event, { INPUT_KEYS::KEY_LSHIFT, INPUT_KEYS::KEY_RSHIFT });
    processModifiers(EVENTFLAG_CONTROL_DOWN, event, { INPUT_KEYS::KEY_LCTRL, INPUT_KEYS::KEY_RCTRL });
    processModifiers(EVENTFLAG_ALT_DOWN, event, { INPUT_KEYS::KEY_LALT, INPUT_KEYS::KEY_RALT });

    if(this->m_currentModifiers & EVENTFLAG_SHIFT_DOWN) std::cout << "[UIRendererThreaded] MODIFIER SHIFT ON" << std::endl;
    if(this->m_currentModifiers & EVENTFLAG_CONTROL_DOWN) std::cout << "[UIRendererThreaded] MODIFIER CONTROL ON" << std::endl;
    if(this->m_currentModifiers & EVENTFLAG_ALT_DOWN) std::cout << "[UIRendererThreaded] MODIFIER ALT ON" << std::endl;
    
    // if (event.keys.contains(INPUT_KEYS::KEY_LCTRL) || event.keys.contains(INPUT_KEYS::KEY_RCTRL))
    // {
    //     this->m_currentModifiers |= EVENTFLAG_CONTROL_DOWN;
    // }
    
    // if (event.keys.contains(INPUT_KEYS::KEY_LALT) || event.keys.contains(INPUT_KEYS::KEY_RALT))
    // {
    //     this->m_currentModifiers |= EVENTFLAG_ALT_DOWN;
    // }

    // Mouse buttons
    // O flag do botão entra no DOWN e sai no UP, antes de enviar (como o cefclient):
    // o move e a roda seguintes levam os botões que continuam pressionados.
    auto sendMouseBtn = [&](INPUT_KEYS key, CefBrowserHost::MouseButtonType btn, uint32_t buttonFlag) {
        auto it = event.keys.find(key);
        if (it == event.keys.end()) return;

        if (it->second == INPUT_KEY_STATES::DOWN)
            this->m_currentModifiers |= buttonFlag;
        else if (it->second == INPUT_KEY_STATES::UP)
            this->m_currentModifiers &= ~buttonFlag;

        CefMouseEvent cefEvent;
        cefEvent.x = mouseX;
        cefEvent.y = mouseY;
        cefEvent.modifiers = m_currentModifiers;

        if (it->second == INPUT_KEY_STATES::DOWN)
            host->SendMouseClickEvent(cefEvent, btn, false, 1);
        else if (it->second == INPUT_KEY_STATES::UP)
            host->SendMouseClickEvent(cefEvent, btn, true, 1);
    };

    sendMouseBtn(INPUT_KEYS::MOUSE_LEFT, MBT_LEFT, EVENTFLAG_LEFT_MOUSE_BUTTON);
    sendMouseBtn(INPUT_KEYS::MOUSE_RIGHT, MBT_RIGHT, EVENTFLAG_RIGHT_MOUSE_BUTTON);
    sendMouseBtn(INPUT_KEYS::MOUSE_MIDDLE, MBT_MIDDLE, EVENTFLAG_MIDDLE_MOUSE_BUTTON);

    // Keyboard keys
    for (const auto& [key, state] : event.keys) {
        uint16_t val = static_cast<uint16_t>(key);
        if (val >= 400) continue; // mouse/gamepad já tratados

        int vk = inputKeyToVirtualKey(key);
        if (vk == 0) continue;

        CefKeyEvent cefEvent;
        cefEvent.windows_key_code = vk;
        cefEvent.modifiers = m_currentModifiers;

        if (state == INPUT_KEY_STATES::DOWN) {
            cefEvent.type = KEYEVENT_KEYDOWN;
            std::cout << "[CEF KEY] KEYDOWN vk=0x" << std::hex << cefEvent.windows_key_code
                      << " modifiers=0x" << cefEvent.modifiers << std::dec << std::endl;
            host->SendKeyEvent(cefEvent);

            // Não enviar CHAR quando Ctrl ou Alt estão ativos (ex: Ctrl+V = paste, não digitar "v")
            if (!(m_currentModifiers & EVENTFLAG_CONTROL_DOWN) && !(m_currentModifiers & EVENTFLAG_ALT_DOWN)) {
                char c = inputKeyToChar(key);
                if (c != 0) {
                    // Converter para minúscula se Shift não está ativo
                    if (!(m_currentModifiers & EVENTFLAG_SHIFT_DOWN) && c >= 'A' && c <= 'Z') {
                        c = c + ('a' - 'A');
                    }
                    cefEvent.type = KEYEVENT_CHAR;
                    cefEvent.character = c;
                    cefEvent.windows_key_code = c;
                    host->SendKeyEvent(cefEvent);
                }
            }
        
        }
        else if (state == INPUT_KEY_STATES::UP) {
            cefEvent.type = KEYEVENT_KEYUP;
            host->SendKeyEvent(cefEvent);
        }
    }
}

} // namespace lite
