#pragma once

#include <iostream>

#include <core/view/View.h>
#include <filament/scene/FilamentScene.h>
#include <filament/view/SDL/SdlInputTranslator.h>

#include <glm/glm.hpp>

#include <SDL.h>
#include <SDL_syswm.h>

namespace lite {

    class SDLFilamentView : public lite::View{

        public:
        
        SDLFilamentView(int width, int height):
        lite::View(),
        m_width(width),
        m_height(height)
        {

        };

        virtual bool Init() override{
            if (SDL_Init(SDL_INIT_VIDEO) < 0) {
                std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
                return false;   // [DV-36] era -1, que virava true no bool
            }
            
            m_window = SDL_CreateWindow(
                "Lite",
                SDL_WINDOWPOS_CENTERED,
                SDL_WINDOWPOS_CENTERED,
                m_width,
                m_height,
                SDL_WINDOW_ALLOW_HIGHDPI |
                SDL_WINDOW_SHOWN |
                SDL_WINDOW_RESIZABLE |
                SDL_WINDOW_FULLSCREEN_DESKTOP
            );

            if (!m_window) {
                std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl;
                return false;
            }

            return true;
        };

        virtual void* getNativeWindow() override
        {
            return getNativeWindowHandle(m_window);
        }

        // [DV-36] O cleanup da ViewThread: destrói a janela e encerra o SDL.
        virtual void Shutdown() override {
            if (m_window) {
                SDL_DestroyWindow(m_window);
                m_window = nullptr;
            }
            SDL_Quit();
        }

        // [DV-36] O laço de SDL_PollEvent da ViewThread (D47). A entrada passa
        // pelo SdlInputTranslator (§3.12); fechar a janela e o resize saem à parte.
        virtual void PollEvents(InputEvent& frame, bool& quit, std::optional<glm::ivec2>& resized) override {
            SDL_Event ev;
            while (SDL_PollEvent(&ev)) {
                switch (ev.type) {
                    case SDL_QUIT:
                        quit = true;
                        break;
                    case SDL_WINDOWEVENT:
                        if (ev.window.event == SDL_WINDOWEVENT_CLOSE) {
                            quit = true;
                        } else if (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                            resized = glm::ivec2(ev.window.data1, ev.window.data2);
                        }
                        break;
                    default:
                        SdlInputTranslator::translate(ev, frame);
                        break;
                }
            }
        }

        virtual glm::vec2 getDimensions() override{
            int fbW = m_width, fbH = m_height;
            SDL_GetWindowSize(m_window, &fbW, &fbH);
            return glm::vec2(fbW, fbH);
        };        

        private:

        SDL_Window* m_window = nullptr;   // [DV-36] o Shutdown roda mesmo com o Init falho
        int m_width;
        int m_height;

        static void* getNativeWindowHandle(SDL_Window* window) {
            SDL_SysWMinfo wmi;
            SDL_VERSION(&wmi.version);
            if (!SDL_GetWindowWMInfo(window, &wmi)) {
                return nullptr;
            }
            #if defined(_WIN32)
                return (void*) wmi.info.win.window;
            #elif defined(__APPLE__)
                return wmi.info.cocoa.window;
            #else
                return (void*) (uintptr_t) wmi.info.x11.window;
            #endif
        }

    };

}