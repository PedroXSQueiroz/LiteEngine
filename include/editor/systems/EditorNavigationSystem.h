#pragma once

#include <core/SceneScopeSystem.h>
#include <core/input/InputEnums.h>
#include <core/input/InputActionEvent.h>
#include <core/concepts/EngineConcepts.h>
#include <core/data/assets/CameraAsset3dInstance.h>
#include <core/threading/EngineThread.h>

#include <cmath>
#include <cstdint>
#include <vector>
#include <memory>
#include <functional>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace lite{

    // [§3.11; DV-40] As seis direções do movimento (W/S/D/A/Espaço/Ctrl esquerdo).
    enum class NAVIGATION_MOVEMENTS : uint8_t {
        FRONT,
        BACK,
        RIGHT,
        LEFT,
        UP,
        DOWN
    };

    // [DECISAO D46; §3.11; DV-40, DV-41] System da SceneThread. Recebe os eventos
    // dos binds e move a CÓPIA da câmera, comitada no lote do update. É template
    // sobre o transform, como o selector e o gizmo (Pedro: "Virar template").
    template <TransformConcept TransformType>
    class EditorNavigationSystem: public SceneScopeSystem {
    
    public:
    bool    mov_front = false
        ,   mov_back = false
        ,   mov_right = false
        ,   mov_left = false
        ,   mov_up = false
        ,   mov_down = false
        ,   mov_active = false;

    bool left_button_down = false;
    
    const float radius              = 5.0f;
    const float VELOCITY_MOVEMENT   = radius * 50.f;
    const float VELOCITY_LOOK       = 0.003f;
    float horizontal_direction      = 0, vertical_direction = 0;

    glm::vec3 center                = glm::vec3(0, 0, 0);
    glm::vec3 offsetEye             = center + glm::vec3(0, radius * 0.3f, radius);
    glm::vec3 offsetCenter          = glm::normalize(center - offsetEye);
    glm::vec2 lastMousePosition     = glm::vec2(0, 0);

    glm::vec3 currentCamLocation    = glm::vec3(0, 0, 0);

    // [§3.11; DV-41, DV-43] A CÓPIA da câmera. A navegação a possui porque é
    // quem escreve nela (Pedro: "a posse vá para os systems"); o selector e o
    // gizmo a pegam emprestada pelo getCamera().
    // [DV-50] Ao receber a cópia, a navegação grava nela a posição inicial (o
    // offsetEye/offsetCenter de sempre) e comita uma vez, no lugar do
    // setCameraState da main antiga (Pedro: "A navegação, ao receber"). Roda na
    // SceneThread (tarefa de setup); o lote sai no primeiro update.
    void setCamera(std::unique_ptr<CameraAsset3dInstance<TransformType>> camera) {
        m_camera = std::move(camera);
        if (!m_camera) return;

        const glm::vec3 target = offsetEye + offsetCenter;
        m_camera->setLocalMatrix(glm::inverse(glm::lookAt(offsetEye, target, glm::vec3(0.0f, 1.0f, 0.0f))));
        m_camera->lookAt(target);   // na cópia, só guarda o alvo (R19)
        ThreadRegistry::current()->queueCommit(*m_camera);
        currentCamLocation = offsetEye;
    }
    CameraAsset3dInstance<TransformType>* getCamera() { return m_camera.get(); }

    // [§3.11; DV-40] Os eventos dos binds (Pedro: "Evento direto"), no lugar do
    // digestInputEvent(SDL_Event). Rodam na SceneThread, no flush (passo 5).

    // O botão direito, pressionar e soltar: liga e desliga olhar + mover. O
    // valor do bind diz qual (1 pressionado, 0 solto). Ressalva do código atual
    // (§3.11): a flag left_button_down é a do botão DIREITO; o nome trocado foi
    // mantido.
    void onLookToggle(const InputActionEvent& event) {
        left_button_down = event.value.x != 0.0f;
    }

    // O movimento do mouse: o valor é o delta (o xrel/yrel de antes), e ele só
    // vira olhar com o botão direito segurado.
    void onLook(const InputActionEvent& event) {
        if(left_button_down)
        {
            horizontal_direction += event.value.x * VELOCITY_LOOK;
            vertical_direction   -= event.value.y * VELOCITY_LOOK;

            const float MAX_PITCH = 1.5f;
            if (vertical_direction >  MAX_PITCH) vertical_direction =  MAX_PITCH;
            if (vertical_direction < -MAX_PITCH) vertical_direction = -MAX_PITCH;

            float yaw   = horizontal_direction;
            float pitch = vertical_direction;

            offsetCenter.x = cos(pitch) * sin(yaw);
            offsetCenter.y = sin(pitch);
            offsetCenter.z = -cos(pitch) * cos(yaw);

        }

        lastMousePosition = event.pointer;
    }

    // W/S/D/A/Espaço/Ctrl esquerdo, pressionar e soltar: o valor diz qual.
    void onMovement(NAVIGATION_MOVEMENTS movement, const InputActionEvent& event) {
        const bool active = event.value.x != 0.0f;
        switch (movement)
        {
        case NAVIGATION_MOVEMENTS::FRONT: mov_front = active; break;
        case NAVIGATION_MOVEMENTS::BACK:  mov_back  = active; break;
        case NAVIGATION_MOVEMENTS::RIGHT: mov_right = active; break;
        case NAVIGATION_MOVEMENTS::LEFT:  mov_left  = active; break;
        case NAVIGATION_MOVEMENTS::UP:    mov_up    = active; break;
        case NAVIGATION_MOVEMENTS::DOWN:  mov_down  = active; break;
        }
    }

    // Após instantiate() (assets criados neste frame já existem), antes do
    // prepareRender. Bom para: rastrear assets novos, lógica de simulação.
    virtual void onFrameBegin(float deltaTime) {
        
        if(left_button_down){
            glm::vec3 front = glm::normalize(offsetCenter);
            glm::vec3 upAbsolute(0, 1, 0);
            glm::vec3 right = glm::normalize(glm::cross(front, upAbsolute));
    
            glm::vec3 movement(0, 0, 0);
            if (mov_front) movement += front;
            if (mov_back)  movement -= front;
            if (mov_right) movement += right;
            if (mov_left)  movement -= right;
            if (mov_up)    movement += upAbsolute;
            if (mov_down)  movement -= upAbsolute;
    
            // [§3.11] O dt da SceneThread (o parâmetro) no lugar do timer static do SDL.
    
            if (glm::length(movement) > 0.001f) {
                offsetEye += glm::normalize(movement) * deltaTime * VELOCITY_MOVEMENT;
            }

            // [§3.11; DV-41] No lugar do onUpdateNavigationCallback → setCameraState:
            // a navegação grava na cópia da câmera o local inteiro (a posição e a
            // rotação do lookAt), além do alvo, e a comita no lote do update. O
            // local inteiro porque o selector e o gizmo tiram o raio do
            // getWorldMatrix da mesma cópia (Pedro: "A navegação grava o local").
            if (m_camera) {
                const glm::vec3 target = offsetEye + offsetCenter;
                m_camera->setLocalMatrix(glm::inverse(glm::lookAt(offsetEye, target, glm::vec3(0.0f, 1.0f, 0.0f))));
                m_camera->lookAt(target);   // na cópia, só guarda o alvo (R19)
                ThreadRegistry::current()->queueCommit(*m_camera);
            }
            currentCamLocation = offsetEye;
        }
    }

    // Após finishRender() (deleções GPU já flushadas). Bom para: limpeza
    // ligada a assets deletados.
    virtual void onFrameEnd(float deltaTime) {

    }

    // ---- Dentro do frame GPU: pulados se prepareRender() retornar false ----

    // Logo após prepareRender() (beginFrame), antes dos preRenderScene.
    virtual void onRenderPrepared(float deltaTime) {}

    // Imediatamente antes de renderScene().
    virtual void preRenderScene(float deltaTime) {}

    // Imediatamente após renderScene().
    virtual void postRenderScene(float deltaTime) {}

    // Após a composição da UI (renderUI), antes de finishRender() (endFrame).
    virtual void onSceneRendered(float deltaTime) {}

    private:
    // [DV-43] A cópia da câmera, possuída pela navegação.
    std::unique_ptr<CameraAsset3dInstance<TransformType>> m_camera;

    };

    


}