#pragma once

#include <vector>
#include <mutex>
#include <string>
#include <thread>
#include <atomic>
#include <chrono>
#include <array>
#include <map>
#include <functional>
#include <memory>

#include <filament/Engine.h>
#include <filament/Scene.h>
#include <filament/View.h>
#include <filament/Camera.h>
#include <filament/Renderer.h>
#include <filament/Texture.h>
#include <filament/Material.h>
#include <filament/MaterialInstance.h>
#include <filament/VertexBuffer.h>
#include <filament/IndexBuffer.h>
#include <filament/RenderableManager.h>
#include <utils/EntityManager.h>

#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>

    #undef interface
    #undef min
    #undef max
#endif

#include "include/cef_app.h"
#include "include/cef_browser.h"
#include "include/cef_client.h"
#include "include/cef_render_handler.h"
#include "include/cef_life_span_handler.h"
#include "include/cef_display_handler.h"
#include "include/cef_load_handler.h"
#include "include/cef_task.h"
#include "include/wrapper/cef_message_router.h"

#include <core/UI/UIRenderer.h>
#include <core/ui/UIThread.h>
#include <core/ui/elements/UIElements.h>
#include <filament/ui/UISurface.h>

namespace lite {

// [DV-44] A UIThread da CEF (Pedro: o CEF_Filament_UIRendererThreaded
// "herdará/implementará essa UIThread"). Tudo o que é da TID_UI mora aqui:
// browser, client, OnPaint, OnQuery, cef_events, a ponte JS, sendInputEvent e
// processModifiers. A m_cefThread só faz CefInitialize/CefShutdown (§3.14). A
// main a cria antes do primeiro launch (DV-02) e é a dona; o renderer e a
// FilamentScene a recebem emprestada.
class CEF_Filament_UIRendererThreaded :
        public UIThread
    ,   public CefClient
    ,   public CefRenderHandler
    ,   public CefLifeSpanHandler
    ,   public CefDisplayHandler
    ,   public CefLoadHandler
    ,   public CefMessageRouterBrowserSide::Handler
    ,   public UIRenderer<filament::Renderer> {
public:
    // [DV-44] Sem o Engine: a main cria a UI antes de o renderer existir, e os
    // recursos Filament da UI são do UISurface (D44).
    CEF_Filament_UIRendererThreaded(uint32_t width, uint32_t height);
    ~CEF_Filament_UIRendererThreaded();

    // [DV-45] O start vira o launch (Pedro: "start vira o launch"): sobe o CEF
    // na m_cefThread, que agenda a primeira bombada na TID_UI, sem esperar o
    // ui_ready. O stop é a descida (D54).
    virtual bool start() override;
    virtual bool stop() override;

    // [§3.12, §3.14] Roda na TID_UI: o handler do bind bruto o chama.
    virtual void sendInputEvent(const InputEvent& event) override;

    // [D44, D65; DV-47] A CÓPIA do UISurface, onde o OnPaint põe os frames. A
    // UIThread a possui, e a tarefa de setup do ui_ready a entrega. Antes dela,
    // o OnPaint não tem onde comitar.
    void setUISurface(std::unique_ptr<UISurface> surface) { m_uiSurface = std::move(surface); }

    void loadUrl(const std::string& url);
    void loadHtml(const std::string& html);
    void resize(uint32_t width, uint32_t height);
    void executeJavaScript(const std::string& code);

    // Nova: versao com throttle para chamadas frequentes
    void executeJavaScriptThrottled(const std::string& code, uint32_t minIntervalMs = 16);

    bool isPageLoaded() const { return m_pageLoaded; }

    // CefClient
    CefRefPtr<CefRenderHandler> GetRenderHandler() override { return this; }
    CefRefPtr<CefLifeSpanHandler> GetLifeSpanHandler() override { return this; }
    CefRefPtr<CefDisplayHandler> GetDisplayHandler() override { return this; }
    CefRefPtr<CefLoadHandler> GetLoadHandler() override { return this; }

    // CefClient - MessageRouter IPC
    bool OnProcessMessageReceived(CefRefPtr<CefBrowser> browser,
                                   CefRefPtr<CefFrame> frame,
                                   CefProcessId source_process,
                                   CefRefPtr<CefProcessMessage> message) override;

    // CefLifeSpanHandler
    void OnAfterCreated(CefRefPtr<CefBrowser> browser) override;
    void OnBeforeClose(CefRefPtr<CefBrowser> browser) override;

    // CefDisplayHandler
    bool OnConsoleMessage(CefRefPtr<CefBrowser> browser,
                          cef_log_severity_t level,
                          const CefString& message,
                          const CefString& source,
                          int line) override;

    // CefLoadHandler
    void OnLoadEnd(CefRefPtr<CefBrowser> browser,
                   CefRefPtr<CefFrame> frame,
                   int httpStatusCode) override;

    // CefRenderHandler
    void GetViewRect(CefRefPtr<CefBrowser> browser, CefRect& rect) override;
    void OnPaint(CefRefPtr<CefBrowser> browser,
                 PaintElementType type,
                 const RectList& dirtyRects,
                 const void* buffer,
                 int width, int height) override;

    // CefMessageRouterBrowserSide::Handler
    bool OnQuery(CefRefPtr<CefBrowser> browser,
                 CefRefPtr<CefFrame> frame,
                 int64_t query_id,
                 const CefString& request,
                 bool persistent,
                 CefRefPtr<CefMessageRouterBrowserSide::Callback> callback) override;

protected:
    // [DV-44, DV-45] As virtuais da UIThread: a bombada pela CefPostDelayedTask,
    // o browser criado na primeira bombada e fechado na última.
    void schedulePump() override;
    void firstPump() override;
    void cleanup() override;

private:
    // [§3.3] A tarefa da bombada, na TID_UI.
    class PumpTask : public CefTask {
    public:
        explicit PumpTask(CEF_Filament_UIRendererThreaded* ui) : m_ui(ui) {}
        void Execute() override { m_ui->pumpOnce(); }
    private:
        CEF_Filament_UIRendererThreaded* m_ui;
        IMPLEMENT_REFCOUNTING(PumpTask);
    };

    // [DV-45] O atraso do reagendamento da bombada (§2.8).
    // [AJUSTE NAO DECIDIDO PELO PEDRO]
    static constexpr int64_t PUMP_DELAY_MS = 1;

    // [DV-47] O tamanho do pool de frames do OnPaint (Pedro: "2, descarta e repinta").
    static constexpr size_t FRAME_POOL_SIZE = 2;

    void cefThreadFunc();
    void processModifiers(int32_t modifier, lite::InputEvent event, std::initializer_list<INPUT_KEYS> keys);

    // Nova: conversao otimizada BGRA->RGBA
    void convertBGRAtoRGBA(const uint8_t* src, uint8_t* dst, size_t pixelCount);

    // Dimensoes
    std::atomic<uint32_t> m_width;
    std::atomic<uint32_t> m_height;

    // [§3.14] A m_cefThread: só CefInitialize/CefShutdown.
    std::thread m_cefThread;
    std::atomic<bool> m_running{false};
    std::string m_initialUrl;   // [DV-45] o browser nasce na primeira bombada, com esta URL

    // CEF
    CefRefPtr<CefBrowser> m_browser;
    std::atomic<bool> m_browserClosed{false};
    std::atomic<bool> m_pageLoaded{false};

    // MessageRouter browser side
    CefRefPtr<CefMessageRouterBrowserSide> m_messageRouter;

    // [D44, D45; DV-47] Saíram o double buffer, os índices, o m_swapMutex e o
    // m_uploadBuffer: o OnPaint escreve num frame livre do pool e o entrega à
    // cópia do UISurface. Só a TID_UI os toca.
    std::array<std::shared_ptr<UISurface::Frame>, FRAME_POOL_SIZE> m_framePool;
    std::unique_ptr<UISurface> m_uiSurface;

    // ========== OTIMIZACAO 3: Throttle para JS ==========
    std::chrono::steady_clock::time_point m_lastJsCallTime;

    //TODO: TURN IN MORE GENERIC?
    std::map<std::string, std::function<void(int)>> cef_events;

    uint32_t m_currentModifiers = 0;
    
    IMPLEMENT_REFCOUNTING(CEF_Filament_UIRendererThreaded);
};

} // namespace lite
