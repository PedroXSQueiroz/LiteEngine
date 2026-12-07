import { useState, useEffect, useRef } from 'react';
import type { ReactElement } from 'react';

import 'bootstrap/dist/css/bootstrap.min.css';
import { Card, Row, Col, Form, Button } from 'react-bootstrap';

import { getElements, setRenderCallback, UIElementDescriptor, type UITreeNodeDescriptor, sendToNative } from './uiStore';
import './UIRoot.css'

function PanelComponent({ descriptor, allElements }: { descriptor: UIElementDescriptor; allElements: UIElementDescriptor[] }) {
  const children = allElements.filter(e => e.parentId === descriptor.id);
  const isRoot = descriptor.parentId === -1;

  const totalCols = children.reduce((max, child) => Math.max(max, child.column + (child.columnSpan || 1)), 1);

  // Peso de cada coluna vindo do C++; colunas sem peso valem 1fr
  const columnWeights = descriptor.columnWeights ?? [];
  const gridTemplateColumns = Array.from({ length: totalCols }, (_, i) => `${columnWeights[i] ?? 1}fr`).join(' ');

  const content = (
    <div style={{
      display: 'grid',
      gridTemplateColumns,
      gap: '6px',
      width: '100%',
      // O grid ocupa a altura do painel: no raiz, a do container; no filho, a da célula
      // (sem efeito quando a célula não tem altura definida)
      height: '100%',
      // Nos filhos, as linhas ficam do tamanho do conteúdo e a sobra vai para o fundo
      // (sem isto, a sobra é repartida entre as linhas). O raiz estica, para o alinhamento vertical
      alignContent: isRoot ? undefined : 'start'
    }}>
      {children.map(child => {
        const horizontalAlign = child.horizontalAlign ?? 'stretch';
        const verticalAlign = child.verticalAlign ?? 'stretch';

        // Célula em flex (linha): justifyContent alinha na horizontal, alignItems na vertical.
        // O stretch horizontal não existe no justifyContent: vira width 100% na div interna.
        const justifyContent = { start: 'flex-start', center: 'center', end: 'flex-end', stretch: 'flex-start' }[horizontalAlign];
        const alignItems = { start: 'flex-start', center: 'center', end: 'flex-end', stretch: 'stretch' }[verticalAlign];

        // A porcentagem, quando informada, prevalece sobre o stretch
        const width = child.widthPercent != null
          ? `${child.widthPercent}%`
          : (horizontalAlign === 'stretch' ? '100%' : undefined);
        const height = child.heightPercent != null ? `${child.heightPercent}%` : undefined;

        return (
          <div
            key={child.id}
            style={{
              gridColumn: `${child.column + 1} / span ${child.columnSpan || 1}`,
              gridRow: `${child.line + 1} / span ${child.lineSpan || 1}`,
              display: 'flex',
              justifyContent,
              alignItems,
              // Sem isto a linha cresce até o conteúdo (ex.: a lista) e passa do painel;
              // com 0, a linha fica no espaço que o painel tem, e o conteúdo rola
              minHeight: 0
            }}
          >
            <div style={{ width, height }}>
              <UIElementRenderer descriptor={child} allElements={allElements} />
            </div>
          </div>
        );
      })}
    </div>
  );
  
  if (isRoot) {
    return <div data-ui-id={descriptor.id} style={{ background: 'transparent', height: '100%' }}>{content}</div>;
  }

  return (
    // Painel filho ocupa a caixa que a célula lhe dá; o body encolhe até ela (minHeight 0)
    <Card data-ui-id={descriptor.id} style={{ height: '100%' }}>
      <Card.Body style={{ minHeight: 0 }}>
        {content}
      </Card.Body>
    </Card>
  );
}

function TextComponent({ descriptor }: { descriptor: UIElementDescriptor }) {
  return <span data-ui-h2={descriptor.id}>{descriptor.text ?? ''}</span>;
}

function TextInputComponent({ descriptor }: { descriptor: UIElementDescriptor }) {
  const [value, setValue] = useState(descriptor.text ?? '');
  const debounceRef = useRef<ReturnType<typeof setTimeout> | null>(null);

  useEffect(() => {
    if (descriptor.text !== undefined) setValue(descriptor.text);
  }, [descriptor.text]);

  const commitValue = (val: string) => {
    console.log(`campo editado:${val}`);
    sendToNative({ id: descriptor.id, type: 'changeValue', value: val });
  };

  return (
    <Form.Group as={Row} data-ui-id={descriptor.id} style={{width:'100%'}} className="align-items-center">
      {descriptor.label && <Form.Label column sm="auto" className='input-label'>{descriptor.label}</Form.Label>}
      <Col>
        <Form.Control
          type="text"
          value={value}
          style={{width:'100%'}}
          onChange={(e) => {
            setValue(e.target.value);
            if (debounceRef.current) clearTimeout(debounceRef.current);
            debounceRef.current = setTimeout(() => commitValue(e.target.value), 400);
          }}
        />
      </Col>
    </Form.Group>
  );
}

function CheckboxComponent({ descriptor }: { descriptor: UIElementDescriptor }) {
  const [checked, setChecked] = useState(descriptor.checked ?? false);

  useEffect(() => {
    if (descriptor.checked !== undefined) setChecked(descriptor.checked);
  }, [descriptor.checked]);

  return (
    <Form.Check
      as={Row}
      data-ui-id={descriptor.id}
      type="checkbox"
      label={descriptor.label ?? ''}
      checked={checked}
      onChange={(e) => {
        setChecked(e.target.checked);
        sendToNative({ id: descriptor.id, type: 'changeValue', value: e.target.checked.toString() });
      }}
    />
  );
}

function ComboBoxComponent({ descriptor }: { descriptor: UIElementDescriptor }) {
  const [selected, setSelected] = useState(descriptor.selectedOption ?? '');

  useEffect(() => {
    if (descriptor.selectedOption !== undefined) setSelected(descriptor.selectedOption);
  }, [descriptor.selectedOption]);

  return (
    <Form.Group as={Row} data-ui-id={descriptor.id}>
      {descriptor.label && <Form.Label>{descriptor.label}</Form.Label>}
      <Col>
        <Form.Select
          value={selected}
          onChange={(e) => {
            setSelected(e.target.value);
            sendToNative({ id: descriptor.id, type: 'changeValue', value: e.target.value });
          }}
        >
          <option value="">Selecione...</option>
          {(descriptor.options ?? []).map(opt => (
            <option key={opt.key} value={opt.key}>{opt.label}</option>
          ))}
        </Form.Select>
      </Col>
    </Form.Group>
  );
}

function ButtonComponent({ descriptor }: { descriptor: UIElementDescriptor }) {
  return (
    <Button
      data-ui-id={descriptor.id}
      variant="primary"
      onClick={() => {
        sendToNative({ id: descriptor.id, type: 'click' });
      }}
    >
      {descriptor.label ?? descriptor.text ?? 'Button'}
    </Button>
  );
}

function TreeComponent({ descriptor }: { descriptor: UIElementDescriptor }) {
  // Expansão e seleção são estado local do React; nós começam recolhidos.
  const [expanded, setExpanded] = useState<Record<number, boolean>>({});
  const [selectedId, setSelectedId] = useState<number | null>(null);

  const renderNodes = (nodes: UITreeNodeDescriptor[], depth: number): ReactElement[] =>
    nodes.flatMap(node => {
      const hasChildren = node.children.length > 0;
      const isExpanded = !!expanded[node.id];
      const isSelected = node.id === selectedId;

      const row = (
        <div
          key={node.id}
          className={`tree-row${isSelected ? ' selected' : ''}`}
          style={{ paddingLeft: `${10 + depth * 16}px` }}
          onClick={() => {
            setSelectedId(node.id);
            sendToNative({ id: descriptor.id, type: 'click', value: node.id.toString() });
          }}
        >
          {hasChildren
            ? (
              <span
                className="tree-caret"
                onClick={(e) => {
                  e.stopPropagation();
                  setExpanded(prev => ({ ...prev, [node.id]: !prev[node.id] }));
                }}
              >
                {isExpanded ? '▾' : '▸'}
              </span>
            )
            : <span className="tree-caret" />}
          <span className="tree-label">{node.label}</span>
        </div>
      );

      return hasChildren && isExpanded
        ? [row, ...renderNodes(node.children, depth + 1)]
        : [row];
    });

  return (
    <div data-ui-id={descriptor.id} className="tree">
      {renderNodes(descriptor.nodes ?? [], 0)}
    </div>
  );
}

function ListComponent({ descriptor, allElements }: { descriptor: UIElementDescriptor; allElements: UIElementDescriptor[] }) {
  // Seleção é estado local do React, como na tree.
  const [selectedId, setSelectedId] = useState<number | null>(null);

  // Só os ids em items aparecem, na ordem deles: um item removido no C++ some
  // daqui mesmo que o descritor continue no store.
  const items = (descriptor.items ?? [])
    .map(itemId => allElements.find(e => e.id === itemId))
    .filter((item): item is UIElementDescriptor => item !== undefined);

  return (
    <div
      data-ui-id={descriptor.id}
      className="list"
      // Ocupa o espaço da célula; o que passar dele rola. alignContent start evita que
      // poucos itens se estiquem para preencher a altura
      style={{
        gridTemplateColumns: `repeat(${descriptor.columns ?? 1}, 1fr)`,
        height: '100%',
        overflowY: 'auto',
        alignContent: 'start'
      }}
    >
      {items.map(item => (
        <div
          key={item.id}
          className={`list-item${item.id === selectedId ? ' selected' : ''}`}
          onClick={() => {
            setSelectedId(item.id);
            sendToNative({ id: descriptor.id, type: 'click', value: item.id.toString() });
          }}
        >
          <UIElementRenderer descriptor={item} allElements={allElements} />
        </div>
      ))}
    </div>
  );
}

function UIElementRenderer({ descriptor, allElements }: { descriptor: UIElementDescriptor; allElements: UIElementDescriptor[] }) {
  switch (descriptor.type) {
    case 'panel':    return <PanelComponent descriptor={descriptor} allElements={allElements} />;
    case 'text':     return <TextComponent descriptor={descriptor} />;
    case 'textInput':return <TextInputComponent descriptor={descriptor} />;
    case 'checkbox': return <CheckboxComponent descriptor={descriptor} />;
    case 'combobox': return <ComboBoxComponent descriptor={descriptor} />;
    case 'button':   return <ButtonComponent descriptor={descriptor} />;
    case 'tree':     return <TreeComponent descriptor={descriptor} />;
    case 'list':     return <ListComponent descriptor={descriptor} allElements={allElements} />;
    default:         return null;
  }
}

export default function UIRoot() {
  const [, setVersion] = useState(0);
  const [isUiReady, setUiReady] =  useState(false);

  useEffect(() => {
    setRenderCallback(() => setVersion(v => v + 1));
    return () => setRenderCallback(() => { /*DOES NOTHING, WHY?*/ });
  }, []);

  useEffect(() => {
    if(!isUiReady)
    {
      console.log('UI READY EVENT SENT');
      
      sendToNative({
        "event": "ui_ready"
      });

      setUiReady(true);
    }
  });

  const allElements = getElements();
  const roots = allElements.filter(e => e.parentId === -1);

  console.log('[CEF UI] ROOT DRAWED')

  return (
    <>
      {roots.map(el => (
        <UIElementRenderer key={el.id} descriptor={el} allElements={allElements} />
      ))}
    </>
  );
}
