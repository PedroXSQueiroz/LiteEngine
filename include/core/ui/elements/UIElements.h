#pragma once

#include <functional>
#include <memory>
#include <vector>
#include <string>
#include <optional>
#include <algorithm>
#include <concepts>

#include <core/concepts/UIRendererConcept.h>
#include <core/threading/EngineThreadBounded.h>
#include <core/ui/elements/UIElementHandler.h>

namespace lite{

    // Alinhamento do conteúdo dentro da célula do grid do painel.
    enum class HorizontalAlign { Start, Center, End, Stretch };
    enum class VerticalAlign { Start, Center, End, Stretch };

    // [DECISAO §3.14; DV-46] Objeto de runtime da UIThread, que é a dona. O
    // applyChanges é de cada elemento (Pedro): a filha lê da cópia os dados dela
    // e chama a ponte do backend, para o browser refletir. A base não tem o que
    // aplicar.
    template<UIRendererConcept URT>
    class UIElement : public EngineThreadBounded {

    public:

        using UIRendererType = URT;

        static const int EMPTY_ELEMENT_ID {-1};

        // Original: a thread dona é a UIThread; o elemento se registra nela (D62).
        UIElement(EngineThread* owner, URT* uiRenderer): EngineThreadBounded(owner), m_uiRenderer(uiRenderer) {};

        virtual bool isFoccused() = 0;
        virtual ~UIElement() = default;
        virtual int draw(
            int parentId = EMPTY_ELEMENT_ID,
            int line = 0,
            int column = 0,
            int lineSpan = 1,
            int columnSpan = 1,
            HorizontalAlign horizontalAlign = HorizontalAlign::Stretch,
            VerticalAlign verticalAlign = VerticalAlign::Stretch,
            std::optional<float> widthPercent = std::nullopt,
            std::optional<float> heightPercent = std::nullopt
        ) {
            this->m_parentId = parentId;
            this->m_currentId = this->m_uiRenderer->nextElementId();
            this->m_uiRenderer->registerElement(this->m_currentId, UIElementHandler(this));

            return this->m_currentId;
        }

        int getId() {return this->m_currentId;}
        void setId(int id) { this->m_currentId = id; }

        void invokeEvent(std::string eventName, std::string value = ""){

            if(this->m_events.contains(eventName))
            {
                this->m_events.at(eventName)(this->m_uiRenderer, this->m_currentId, value);
            }

        }

        void registerEvent(std::string name, std::function<void(URT* renderer, int id, std::string value)> callback){
            this->m_events.emplace(name, callback);
        }

        // [DV-46] Nada em comum a aplicar: cada filha sobrescreve.
        void applyChanges(const EngineThreadBounded& /*src*/, const FlushAccess&) override {}

    protected:

        // [DV-46] Cópia mínima: o id e o pai. Os eventos ficam no original, e a
        // cópia não chama a ponte do backend (R19).
        UIElement(const UIElement& original, CopyTag tag)
            : EngineThreadBounded(original, tag)
            , m_uiRenderer(original.m_uiRenderer)
            , m_parentId(original.m_parentId)
            , m_currentId(original.m_currentId) {}

        std::map<std::string, std::function<void(URT* renderer, int id, std::string value)>> m_events;

        URT* m_uiRenderer;
        int m_parentId{ EMPTY_ELEMENT_ID };
        int m_currentId{ EMPTY_ELEMENT_ID };

    };

    template<UIRendererConcept URT>
    class UIPanelElement : public UIElement<URT>{

    public:

        struct PanelGridCell {
        public:
            PanelGridCell(
                    std::unique_ptr<UIElement<URT>> uiElememnt
                ,   int line
                ,   int column
                ,   int lineSpan = 0
                ,   int columnSpan = 0
                ,   HorizontalAlign horizontalAlign = HorizontalAlign::Stretch
                ,   VerticalAlign verticalAlign = VerticalAlign::Stretch
                ,   std::optional<float> widthPercent = std::nullopt
                ,   std::optional<float> heightPercent = std::nullopt
            ):  m_uiElememnt(std::move(uiElememnt)),
                m_line(line),
                m_column(column),
                m_lineSpan(lineSpan),
                m_columnSpan(columnSpan),
                m_horizontalAlign(horizontalAlign),
                m_verticalAlign(verticalAlign),
                m_widthPercent(widthPercent),
                m_heightPercent(heightPercent) {};

            virtual int getColumn()     { return this->m_column; }
            virtual int getLine()       { return this->m_line; }
            virtual int getColumnSpan() { return this->m_columnSpan; }
            virtual int getLineSpan()   { return this->m_lineSpan; }

            virtual HorizontalAlign getHorizontalAlign()     { return this->m_horizontalAlign; }
            virtual VerticalAlign getVerticalAlign()         { return this->m_verticalAlign; }
            virtual std::optional<float> getWidthPercent()   { return this->m_widthPercent; }
            virtual std::optional<float> getHeightPercent()  { return this->m_heightPercent; }

            UIElement<URT>* getElement() { return this->m_uiElememnt.get(); }

        private:

            int m_column;
            int m_line;
            int m_lineSpan;
            int m_columnSpan;

            // Layout do conteúdo dentro da célula; porcentagem como no CSS (50 = 50%).
            HorizontalAlign m_horizontalAlign;
            VerticalAlign m_verticalAlign;
            std::optional<float> m_widthPercent;
            std::optional<float> m_heightPercent;

            std::unique_ptr<UIElement<URT>> m_uiElememnt;   // [DV-46] o painel possui o filho
        };

        // columnWeights: peso relativo de cada coluna (2 e 1 = a primeira tem o
        // dobro da segunda); vazio = colunas iguais; colunas sem peso valem 1.
        UIPanelElement(EngineThread* owner, URT* renderer, std::vector<float> columnWeights = {}):
            UIElement<URT>(owner, renderer)
        ,   m_childElements(std::vector<PanelGridCell>())
        ,   m_columnWeights(std::move(columnWeights))
        {};

        // [DV-46] O painel passa a possuir o filho; devolve o ponteiro emprestado.
        UIElement<URT>* addChildComponent(std::unique_ptr<UIElement<URT>> element,
            int line,
            int column,
            int lineSpan = 0,
            int columnSpan = 0,
            HorizontalAlign horizontalAlign = HorizontalAlign::Stretch,
            VerticalAlign verticalAlign = VerticalAlign::Stretch,
            std::optional<float> widthPercent = std::nullopt,
            std::optional<float> heightPercent = std::nullopt
        ){
            UIElement<URT>* added = element.get();

            this->addChildComponent(
                PanelGridCell(
                    std::move(element),
                    line,
                    column,
                    lineSpan,
                    columnSpan,
                    horizontalAlign,
                    verticalAlign,
                    widthPercent,
                    heightPercent
                )
            );

            return added;
        }

        void addChildComponent(PanelGridCell cell){
            this->m_childElements.push_back(std::move(cell));
        }

        virtual int drawContainer(
            int parentId,
            int line,
            int column,
            int lineSpan = 0,
            int columnSpan = 0,
            HorizontalAlign horizontalAlign = HorizontalAlign::Stretch,
            VerticalAlign verticalAlign = VerticalAlign::Stretch,
            std::optional<float> widthPercent = std::nullopt,
            std::optional<float> heightPercent = std::nullopt
        ) = 0;

        virtual int draw(
            int parentId = UIElement<URT>::EMPTY_ELEMENT_ID,
            int line = 0,
            int column = 0,
            int lineSpan = 0,
            int columnSpan = 0,
            HorizontalAlign horizontalAlign = HorizontalAlign::Stretch,
            VerticalAlign verticalAlign = VerticalAlign::Stretch,
            std::optional<float> widthPercent = std::nullopt,
            std::optional<float> heightPercent = std::nullopt
        ){

            int idContainer = drawContainer(
                parentId,
                line,
                column,
                lineSpan,
                columnSpan,
                horizontalAlign,
                verticalAlign,
                widthPercent,
                heightPercent
            );

            for(PanelGridCell& currentInnerElement : m_childElements)
            {
                if(currentInnerElement.getElement()->getId() == UIElement<URT>::EMPTY_ELEMENT_ID)
                {
                    currentInnerElement.getElement()->setId(this->m_uiRenderer->nextElementId());
                }

                int idInnerElement = currentInnerElement.getElement()->draw(
                        this->m_currentId
                    ,   currentInnerElement.getLine()
                    ,   currentInnerElement.getColumn()
                    ,   currentInnerElement.getLineSpan()
                    ,   currentInnerElement.getColumnSpan()
                    ,   currentInnerElement.getHorizontalAlign()
                    ,   currentInnerElement.getVerticalAlign()
                    ,   currentInnerElement.getWidthPercent()
                    ,   currentInnerElement.getHeightPercent()
                );
            }

            return idContainer;
        };

        std::vector<PanelGridCell> m_childElements;

    protected:

        std::vector<float> m_columnWeights;

        // [DV-46] Cópia mínima: sem os filhos, que são objetos próprios.
        UIPanelElement(const UIPanelElement& original, CopyTag tag)
            : UIElement<URT>(original, tag) {}

    };

    template<UIRendererConcept URT>
    class UITextElement : public UIElement<URT>{

    public:

        UITextElement(EngineThread* owner, URT* renderer): UIElement<URT>(owner, renderer) {};

        virtual std::string getText() = 0;
        virtual bool setText(std::string text) = 0;

    protected:

        UITextElement(const UITextElement& original, CopyTag tag) : UIElement<URT>(original, tag) {}

    };

    template<UIRendererConcept URT>
    class UICheckBoxElement : public UIElement<URT>{

    public:

        UICheckBoxElement(EngineThread* owner, URT* uiRenderer): UIElement<URT>(owner, uiRenderer) {};

        virtual bool isChecked() = 0;
        virtual bool setChecked(bool check) = 0;

    protected:

        // [DV-46] Os callbacks ficam no original.
        UICheckBoxElement(const UICheckBoxElement& original, CopyTag tag) : UIElement<URT>(original, tag) {}

        std::vector<std::function<void(bool)>> onCheckValueChange;

    };

    template<UIRendererConcept URT>
    class UIComboBoxInputElement : public UIElement<URT>{

    public:

        UIComboBoxInputElement(EngineThread* owner, URT* uiRenderer): UIElement<URT>(owner, uiRenderer) {};

        virtual bool addOption(std::string key, std::string label) = 0;
        virtual std::string getSelectedOption() = 0;

        bool setSelectedOption(std::string key){
            LITE_CHECK_ACCESS();   // [D58; DV-55]
            if( this->updateInput(key) ) {
                this->notifyChange();
                return true;
            }
            return false;
        };

    protected:

        // [DV-46] Os callbacks ficam no original.
        UIComboBoxInputElement(const UIComboBoxInputElement& original, CopyTag tag) : UIElement<URT>(original, tag) {}

        void notifyChange(){
            std::string currentSelectedOption = this->getSelectedOption();

            for(std::function<void(std::string)> currentCallback : this->onSelectValueChange){
                currentCallback(currentSelectedOption);
            }
        };

        virtual bool updateInput(std::string key) = 0;
        std::vector<std::function<void(std::string)>> onSelectValueChange;

    };

    template<UIRendererConcept URT>
    class UITextInputElement : public UIElement<URT>{

    public:

        UITextInputElement(EngineThread* owner, URT* uiRenderer, std::string label): UIElement<URT>(owner, uiRenderer), m_label(label) {};

        virtual std::string getText() = 0;
        bool setText(std::string text){
            LITE_CHECK_ACCESS();   // [D58; DV-55]

            if(this->updateInput(text)){
                this->notifyChange(text);
                return true;
            }

            return false;
        };

        void notifyChange(std::string text = ""){

            if(text == "")
            {
                text = this->getText();
            }

            for( std::function<void(std::string)> currentCallback : this->onTextChange ){
                currentCallback(text);
            }
        };

    protected:

        // [DV-46] O rótulo vai na cópia; os callbacks ficam no original.
        UITextInputElement(const UITextInputElement& original, CopyTag tag)
            : UIElement<URT>(original, tag), m_label(original.m_label) {}

        virtual bool updateInput(std::string text) = 0;
        std::vector<std::function<void(std::string)>> onTextChange;

        std::string m_label;
    };

    template<UIRendererConcept URT>
    class UITabElement : public UIElement<URT>{

    };

    template<UIRendererConcept URT>
    class UIButtonElement : public UIElement<URT>{

    public:

        UIButtonElement(EngineThread* owner, URT* uiRenderer): UIElement<URT>(owner, uiRenderer) {};

        void onClick(){
            for(std::function<void(UIButtonElement*)> currentCallback : this->onClickCallbacks){
                currentCallback(this);
            }
        }

        std::vector<std::function<void(UIButtonElement*)>> onClickCallbacks;

    protected:

        // [DV-46] Os callbacks ficam no original.
        UIButtonElement(const UIButtonElement& original, CopyTag tag) : UIElement<URT>(original, tag) {}

    };

    template<UIRendererConcept URT, typename DataType>
    class UITreeElement : public UIElement<URT>{

    public:

        struct UITreeComponentNode {

            friend UITreeElement;

        public:

            std::vector<UITreeComponentNode> children;
            std::string label;
            int id;
            DataType data;

        private:

            UITreeComponentNode(int id, std::string label, DataType data):
                children(),
                label(label),
                id(id),
                data(data) {};
        };

        UITreeElement(EngineThread* owner, URT* uiRenderer): UIElement<URT>(owner, uiRenderer) {};

        std::optional<UITreeComponentNode> createNode(std::string label, DataType data, int parentId = -1){

            std::vector<UITreeComponentNode>* targetList = &this->m_nodes;

            if(parentId != -1)
            {
                std::vector<UITreeComponentNode>* parentList = this->findNodeList(this->m_nodes, parentId);
                if(!parentList) return std::nullopt;

                auto parent = std::find_if(parentList->begin(), parentList->end(),
                    [parentId](const UITreeComponentNode& node) { return node.id == parentId; });

                targetList = &parent->children;
            }

            UITreeComponentNode newNode(this->m_nextNodeId++, label, data);
            targetList->push_back(newNode);

            this->redrawTree();

            return newNode;
        }

        bool updateNode(std::string label, DataType data, int nodeId){

            std::vector<UITreeComponentNode>* nodeList = this->findNodeList(this->m_nodes, nodeId);
            if(!nodeList) return false;

            auto node = std::find_if(nodeList->begin(), nodeList->end(),
                [nodeId](const UITreeComponentNode& currentNode) { return currentNode.id == nodeId; });

            node->label = label;
            node->data = data;

            this->redrawTree();

            return true;
        }

        bool removeNode(int nodeId){

            std::vector<UITreeComponentNode>* nodeList = this->findNodeList(this->m_nodes, nodeId);
            if(!nodeList) return false;

            std::erase_if(*nodeList,
                [nodeId](const UITreeComponentNode& currentNode) { return currentNode.id == nodeId; });

            this->redrawTree();

            return true;
        }

        std::optional<UITreeComponentNode> getNode(int nodeId){

            std::vector<UITreeComponentNode>* nodeList = this->findNodeList(this->m_nodes, nodeId);
            if(!nodeList) return std::nullopt;

            return *std::find_if(nodeList->begin(), nodeList->end(),
                [nodeId](const UITreeComponentNode& currentNode) { return currentNode.id == nodeId; });
        }

    protected:

        // [DV-46] Cópia mínima: o id e o pai (base) + os nós da árvore. Os eventos
        // ficam no original.
        UITreeElement(const UITreeElement& original, CopyTag tag)
            : UIElement<URT>(original, tag)
            , m_nodes(original.m_nodes) {}

        // Envia a arvore inteira (m_nodes) de uma vez para a implementacao concreta.
        virtual void redrawTree() = 0;

        std::vector<UITreeComponentNode> m_nodes;
        int m_nextNodeId{ 0 };

    private:

        // Devolve a lista (raizes ou children de algum no) que contem o no nodeId; nullptr se nao existir.
        std::vector<UITreeComponentNode>* findNodeList(std::vector<UITreeComponentNode>& nodes, int nodeId){

            for(UITreeComponentNode& currentNode : nodes)
            {
                if(currentNode.id == nodeId) return &nodes;

                std::vector<UITreeComponentNode>* found = this->findNodeList(currentNode.children, nodeId);
                if(found) return found;
            }

            return nullptr;
        }

    };
    
    template<typename UIElementTemplate>
    concept UIElementConcept =  requires { typename UIElementTemplate::UIRendererType; } 
                        &&      std::derived_from<UIElementTemplate, UIElement<typename UIElementTemplate::UIRendererType>>;

    // Lista de elementos de UI dispostos numa grade de colunas fixas. Diferente
    // da tree, os itens são ELEMENTOS (ChildElementType), não dados: a lista os
    // possui, como o painel possui os filhos, e cada item se desenha sozinho
    // como filho da lista. A posição de cada item sai da ordem de inserção.
    template<UIRendererConcept URT, UIElementConcept ChildElementType>
    class UIListElement : public UIElement<URT>{

    public:

        UIListElement(EngineThread* owner, URT* uiRenderer, int columns):
            UIElement<URT>(owner, uiRenderer),
            m_columns(columns) {};

        // A lista passa a possuir o item; devolve o ponteiro emprestado. Se a
        // lista já foi desenhada, o item se desenha agora.
        ChildElementType* addItem(std::unique_ptr<ChildElementType> item){

            ChildElementType* added = item.get();
            this->m_items.push_back(std::move(item));

            if(this->m_currentId != UIElement<URT>::EMPTY_ELEMENT_ID)
            {
                this->drawItem(added, static_cast<int>(this->m_items.size()) - 1);
            }

            this->redrawList();

            return added;
        }

        bool removeItem(int itemId){

            size_t removed = std::erase_if(this->m_items,
                [itemId](const std::unique_ptr<ChildElementType>& currentItem) { return currentItem->getId() == itemId; });

            if(removed == 0) return false;

            this->redrawList();

            return true;
        }

        // Ponteiro emprestado (a lista é a dona); nullptr se não existir.
        ChildElementType* getItem(int itemId){

            auto item = std::find_if(this->m_items.begin(), this->m_items.end(),
                [itemId](const std::unique_ptr<ChildElementType>& currentItem) { return currentItem->getId() == itemId; });

            if(item == this->m_items.end()) return nullptr;

            return item->get();
        }

        int getColumns() { return this->m_columns; }

    protected:

        // [DV-46] Cópia mínima: o id e o pai (base) + as colunas. Os itens NÃO
        // vão, como no painel: são objetos próprios. Ver memory
        // ui-list-element-copy-without-items.
        UIListElement(const UIListElement& original, CopyTag tag)
            : UIElement<URT>(original, tag)
            , m_columns(original.m_columns) {}

        // Envia a ordem dos itens (os ids) de uma vez para a implementação concreta.
        virtual void redrawList() = 0;

        // Desenha todos os itens como filhos da lista; para o draw() concreto.
        void drawItems(){
            for(int index = 0; index < static_cast<int>(this->m_items.size()); ++index)
            {
                this->drawItem(this->m_items[index].get(), index);
            }
        }

        std::vector<std::unique_ptr<ChildElementType>> m_items;
        int m_columns;

    private:

        // Linha e coluna saem do índice na lista.
        void drawItem(ChildElementType* item, int index){
            item->draw(
                this->m_currentId,
                index / this->m_columns,
                index % this->m_columns,
                1,
                1,
                HorizontalAlign::Stretch,
                VerticalAlign::Start
            );
        }

    };
    

    template<typename T>
    void UIElementHandler::invokeEvents(std::string eventName, std::string value){
        UIElement<T>* currentElement = static_cast<UIElement<T>*>(m_elementPtr);
        currentElement->invokeEvent(eventName, value);
    }

}
