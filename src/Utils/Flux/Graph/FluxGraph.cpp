//
// Created by Monika on 18.08.2026.
//

#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Flux/Graph/FluxGraphCompileContext.h>
#include <Utils/Flux/Graph/FluxGraphCompiler.h>
#include <Utils/Flux/IR/FluxProgram.h>
#include <Utils/Flux/Graph/FluxCompileUtils.h>
#include <Utils/Common/EnumReflector.h>
#include <Utils/Memory/Allocator.h>
#include <Utils/Memory/MemoryLiterals.h>
#include <Utils/Reflection/Method.h>
#include <Utils/Reflection/TypeInfoSerialization.h>
#include <Utils/Reflection/VTable.h>
#include <Utils/Serialization/JsonSerialization.h>

#include <Codegen/FluxGraph.generated.hpp>

namespace SR_FLUX_NS {
    /// ================================================== FluxGraph ===================================================

    FluxGraph::FluxGraph()
        : Super()
    {
        m_allocator = (IAllocator*)(new UnSynchronizedPoolAllocator());
        m_nodes = Vector<FluxGraphNode>(m_allocator.Get());
        m_links = Vector<FluxGraphLink>(m_allocator.Get());
        m_variables = Map<StringAtom, Reflection::Value>(m_allocator.Get());
    }

    FluxGraph::~FluxGraph() {
        /// тело функции может пережить владельца, если на него есть ссылка
        for (auto&& function : m_functions) {
            if (auto&& pBody = function.GetGraph()) {
                pBody->m_pOwner = nullptr;
            }
        }

        std::exchange(m_nodes, {});
        std::exchange(m_links, {});
        std::exchange(m_variables, {});
    }

    FluxGraph::FluxGraph(const FluxGraph& other)
        : Super()
        , m_allocator(new UnSynchronizedPoolAllocator())
    {
        m_nodes = Vector<FluxGraphNode>(m_allocator.Get(), other.m_nodes.begin(), other.m_nodes.end());
        m_links = Vector<FluxGraphLink>(m_allocator.Get(), other.m_links.begin(), other.m_links.end());
        m_variables = Map<StringAtom, Reflection::Value>(m_allocator.Get(), other.m_variables);
        m_nextNodeId = other.m_nextNodeId;
        m_domain = other.m_domain;
        m_functions = other.m_functions;
        CloneNatives();
        BindFunctions();
        RebuildNodeIndex();
    }

    FluxGraph& FluxGraph::operator=(const FluxGraph& other) {
        if (this != &other) {
            auto&& pNewAllocator = (IAllocator*)(new UnSynchronizedPoolAllocator());
            m_nodes = Vector<FluxGraphNode>(pNewAllocator, other.m_nodes.begin(), other.m_nodes.end());
            m_links = Vector<FluxGraphLink>(pNewAllocator, other.m_links.begin(), other.m_links.end());
            m_variables = Map<StringAtom, Reflection::Value>(pNewAllocator, other.m_variables);
            m_allocator = pNewAllocator;
            m_nextNodeId = other.m_nextNodeId;
            m_domain = other.m_domain;
            m_functions = other.m_functions;
            CloneNatives();
            BindFunctions();
            RebuildNodeIndex();
            Invalidate();
        }
        return *this;
    }

    void FluxGraph::CloneNatives() {
        for (auto&& node : m_nodes) {
            if (node.GetNative()) {
                node.SetNative(FluxNativeNode::Clone(*node.GetNative()));
            }
        }
        BindNatives();
    }

    void FluxGraph::BindNatives() {
        for (auto&& node : m_nodes) {
            if (node.GetNative()) {
                node.GetNative()->SetGraph(this);
            }
        }
    }

    void FluxGraph::BindFunctions() {
        for (auto&& function : m_functions) {
            if (auto&& pBody = function.GetGraph()) {
                pBody->m_pOwner = this;
            }
        }
    }

    void FluxGraph::RebuildNodeIndex() {
        m_nodeIndices.clear();
        m_nodeIndices.reserve(m_nodes.size());
        for (uint32_t i = 0; i < m_nodes.size(); ++i) {
            m_nodeIndices.emplace(m_nodes[i].GetId(), i);
        }
    }

    void FluxGraph::Invalidate() noexcept {
        m_isCompiled = false;
        ++m_revision;
        if (m_pOwner) {
            m_pOwner->Invalidate();
        }
    }

    void FluxGraph::OnPostLoad() {
        Super::OnPostLoad();

        for (auto&& node : m_nodes) {
            if (node.GetId() != FluxInvalidNode && node.GetId() >= m_nextNodeId) {
                m_nextNodeId = node.GetId() + 1;
            }
        }

        BindNatives();
        BindFunctions();
        RebuildNodeIndex();
        Invalidate();
    }

    void FluxGraph::CloneTo(SRClass& clone) const {
        /// поэлементное копирование свойств перенесло бы в клон аллокатор этого графа
        static_cast<FluxGraph&>(clone) = *this;
    }

    Optional<FluxProgram> FluxGraph::Compile() const {
        return FluxGraphCompiler(*this).Compile();
    }

    const FluxProgram* FluxGraph::GetProgram() const {
        if (m_isCompiled) {
            return &m_program;
        }

        m_isCompiled = true;

        Optional<FluxProgram> compiled = Compile();
        m_isProgramFailed = !compiled.has_value();

        if (m_isProgramFailed) {
            if (m_programRevision != 0) {
                return &m_program;
            }
            compiled = FluxProgram();
        }

        /// правки без влияния на код (перемещение узлов) не должны пересоздавать рантаймы и сбрасывать их состояние
        String code;
        compiled->SaveToString(code);
        if (m_programRevision == 0 || code != m_programCode) {
            m_program = std::move(compiled.value());
            m_programCode = std::move(code);
            ++m_programRevision;
            return &m_program;
        }

        /// отладочные поля в текст не входят, а при совпадении текста инструкции соответствуют друг другу
        auto&& instructions = compiled->instructions;
        if (instructions.size() == m_program.instructions.size()) {
            for (SizeType i = 0; i < instructions.size(); ++i) {
                m_program.instructions[i].debugId = instructions[i].debugId;
                m_program.instructions[i].debugGraph = instructions[i].debugGraph;
            }
        }

        return &m_program;
    }

    /// ============================================== Подготовительные проходы =========================================

    void FluxGraph::CollectStorage(FluxGraphCompileContext& context) const {
        for (auto&& [name, value] : m_variables) {
            const uint32_t index = AddVariable(context, value, true);
            if (index == SR_UINT32_MAX) {
                SR_ERROR("FluxGraph::CollectStorage() : failed to serialize variable \"{}\"!", name);
                context.hasErrors = true;
                return;
            }
            context.storageIndices.emplace(name, index);
        }
    }

    void FluxGraph::CollectConstants(FluxGraphCompileContext& context) const {
        for (auto&& node : m_nodes) {
            const uint32_t nodeId = node.GetId();

            if (node.GetType() == FluxGraphNodeType::Constant) {
                /// if not linked, the constant is not used and does not need to be serialized
                if (!FindOutputLink(nodeId, 0)) {
                    context.constantIndices.emplace(MakeFluxValueKey(nodeId, 0), SR_UINT32_MAX);
                    continue;
                }

                const uint32_t index = AddVariable(context, node.GetConstant(), false);
                if (index == SR_UINT32_MAX) {
                    SR_ERROR("FluxGraph::CollectConstants() : failed to serialize constant of node {}!", nodeId);
                    context.hasErrors = true;
                    return;
                }
                context.constantIndices.emplace(MakeFluxValueKey(nodeId, 0), index);
                continue;
            }

            /// шаг цикла по умолчанию, если пин шага не подключен
            if (node.GetType() == FluxGraphNodeType::For && !FindInputLink(nodeId, 3)) {
                const uint32_t index = AddVariable(context, Reflection::Value::Create<int32_t>(1), false);
                if (index == SR_UINT32_MAX) {
                    SR_ERROR("FluxGraph::CollectConstants() : failed to create default step of node {}!", nodeId);
                    context.hasErrors = true;
                    return;
                }
                context.constantIndices.emplace(MakeFluxValueKey(nodeId, 3), index);
                continue;
            }

            /// входной пин выходного аргумента разрешается не подключать - тогда метод получает
            /// значение по умолчанию, которое узел тут же публикует изменённым на выходном пине
            if (node.GetType() == FluxGraphNodeType::Invoke || node.GetType() == FluxGraphNodeType::Evaluate) {
                auto&& pMethod = node.GetCallable().FindMethodMeta();
                if (!pMethod) {
                    continue;
                }

                const uint32_t firstArgumentPin = GetFirstArgumentPin(node.GetType(), node.GetCallable());

                for (uint32_t param = 0; param < pMethod->GetParamsCount(); ++param) {
                    const uint32_t pin = firstArgumentPin + param;
                    if (!pMethod->IsOutputParam(param) || FindInputLink(nodeId, pin)) {
                        continue;
                    }

                    const uint32_t index = AddVariable(context, MakeDefaultValue(pMethod->GetParam(param).pTypeInfo), false);
                    if (index == SR_UINT32_MAX) {
                        SR_ERROR("FluxGraph::CollectConstants() : failed to create default value for argument \"{}\" of node {}! Connect the pin explicitly.",
                            pMethod->GetParam(param).name, nodeId);
                        context.hasErrors = true;
                        return;
                    }
                    context.constantIndices.emplace(MakeFluxValueKey(nodeId, pin), index);
                }
                continue;
            }

            const FluxFunction* pFunction = nullptr;
            if (node.GetType() == FluxGraphNodeType::CallFunction && context.pRoot) {
                pFunction = context.pRoot->FindFunction(node.GetName());
            }
            else if (node.GetType() == FluxGraphNodeType::FunctionReturn) {
                pFunction = context.pFunction;
            }

            if (!pFunction) {
                continue;
            }

            auto&& parameters = node.GetType() == FluxGraphNodeType::CallFunction ? pFunction->GetInputs() : pFunction->GetOutputs();
            for (uint32_t i = 0; i < parameters.size(); ++i) {
                if (FindInputLink(nodeId, i + 1)) {
                    continue;
                }
                const uint32_t index = AddVariable(context, parameters[i].GetValue(), false);
                if (index == SR_UINT32_MAX) {
                    SR_ERROR("FluxGraph::CollectConstants() : parameter \"{}\" of function \"{}\" has no value! Connect pin {} of node {} explicitly.",
                        parameters[i].GetName(), pFunction->GetName(), i + 1, nodeId);
                    context.hasErrors = true;
                    return;
                }
                context.constantIndices.emplace(MakeFluxValueKey(nodeId, i + 1), index);
            }
        }

        /// выходы функции, поток которой завершился без узла FunctionReturn
        if (context.pFunction) {
            for (auto&& output : context.pFunction->GetOutputs()) {
                const uint32_t index = AddVariable(context, output.GetValue(), false);
                if (index == SR_UINT32_MAX) {
                    SR_ERROR("FluxGraph::CollectConstants() : output \"{}\" of function \"{}\" has no value!", output.GetName(), context.pFunction->GetName());
                    context.hasErrors = true;
                    return;
                }
                context.functionDefaultOutputs.emplace_back(index);
            }
        }
    }

    void FluxGraph::CollectUsages(FluxGraphCompileContext& context) const {
        for (auto&& link : m_links) {
            const uint32_t sourceNode = link.GetSourceNode();
            const uint32_t targetNode = link.GetTargetNode();

            auto&& pSourceNode = GetNode(sourceNode);
            if (!pSourceNode || !GetNode(targetNode)) {
                SR_ERROR("FluxGraph::CollectUsages() : link references an unknown node!");
                context.hasErrors = true;
                return;
            }

            if (IsDataOutputPin(pSourceNode->GetType(), link.GetSourcePin())) {
                ++context.dataUseCount[MakeFluxValueKey(sourceNode, link.GetSourcePin())];
            }
            else {
                ++context.flowInputCount[targetNode];
            }
        }
    }

    /// ==================================================== Связи =====================================================

    const FluxGraphLink* FluxGraph::FindInputLink(const uint32_t nodeId, const uint32_t pinIndex) const {
        for (auto&& link : m_links) {
            if (link.GetTargetNode() == nodeId && link.GetTargetPin() == pinIndex) {
                return &link;
            }
        }
        return nullptr;
    }

    const FluxGraphLink* FluxGraph::FindOutputLink(const uint32_t nodeId, const uint32_t pinIndex) const {
        for (auto&& link : m_links) {
            if (link.GetSourceNode() == nodeId && link.GetSourcePin() == pinIndex) {
                return &link;
            }
        }
        return nullptr;
    }

    uint32_t FluxGraph::GetMaxInputPin(const uint32_t nodeId) const {
        uint32_t maxPin = 0;
        for (auto&& link : m_links) {
            if (link.GetTargetNode() == nodeId) {
                maxPin = SR_MAX(maxPin, link.GetTargetPin());
            }
        }
        return maxPin;
    }

    uint32_t FluxGraph::GetMaxOutputPin(const uint32_t nodeId) const {
        uint32_t maxPin = 0;
        for (auto&& link : m_links) {
            if (link.GetSourceNode() == nodeId) {
                maxPin = SR_MAX(maxPin, link.GetSourcePin());
            }
        }
        return maxPin;
    }

    uint32_t FluxGraph::AddVariable(FluxGraphCompileContext& context, const Reflection::Value& value, const bool isStorage) const {
        if (!value.IsValid()) {
            return SR_UINT32_MAX;
        }

        String type;
        Reflection::SaveTypeInfo(type, &value.GetTypeInfo());
        if (type.empty()) {
            return SR_UINT32_MAX;
        }

        JsonSerializer serializer;
        serializer.SetPrettyPrint(false);
        Reflection::SerializeValue(value, serializer);
        const String serialized = serializer.ToStringBase();

        auto&& program = *context.program;
        auto&& variables = isStorage ? program.storage : program.constants;

        /// одинаковые константы схлопываются - это уменьшает адресное пространство программы.
        /// Ячейки хранилища схлопывать нельзя, они адресуются по имени переменной
        if (!isStorage) {
            for (uint32_t i = 0; i < variables.size(); ++i) {
                if (variables[i].type == type && variables[i].value == serialized) {
                    return i;
                }
            }
        }

        FluxVariable& variable = variables.emplace_back();
        variable.type = String(program.allocator.Get());
        variable.value = String(program.allocator.Get());
        variable.type += type;
        variable.value += serialized;

        return static_cast<uint32_t>(variables.size() - 1);
    }

    uint32_t FluxGraph::AddNode(const FluxGraphNode& node) {
        auto&& added = m_nodes.emplace_back(node);
        added.SetId(m_nextNodeId++);
        m_nodeIndices.emplace(added.GetId(), static_cast<uint32_t>(m_nodes.size() - 1));

        if (added.GetNative() && added.GetNative()->GetGraph()) {
            if (auto&& pClone = FluxNativeNode::Clone(*added.GetNative())) {
                added.SetNative(pClone);
            }
        }

        if (added.GetNative()) {
            added.GetNative()->SetGraph(this);
        }

        Invalidate();
        return added.GetId();
    }

    void FluxGraph::AddLink(const FluxGraphLink& link) {
        /// дубликат связи удвоил бы число входящих потоков узла и создал бы метку слияния на ровном месте
        if (m_links.find_if([&link](const FluxGraphLink& other) { return other == link; }) != m_links.end()) {
            return;
        }
        m_links.emplace_back(link);
        Invalidate();
    }

    void FluxGraph::RemoveNode(const uint32_t nodeId) {
        auto&& pNodeIt = m_nodes.find_if([nodeId](const FluxGraphNode& node) { return node.GetId() == nodeId; });
        if (pNodeIt == m_nodes.end()) {
            SR_WARN("FluxGraph::RemoveNode() : node {} not found!", nodeId);
            return;
        }

        std::erase_if(m_links, [nodeId](const FluxGraphLink& link) {
            return link.GetSourceNode() == nodeId || link.GetTargetNode() == nodeId;
        });

        m_nodes.erase(pNodeIt);
        RebuildNodeIndex();
        Invalidate();
    }

    void FluxGraph::RemoveLink(const uint32_t sourceNode, const uint32_t sourcePin, const uint32_t targetNode, const uint32_t targetPin) {
        std::erase_if(m_links, [&](const FluxGraphLink& link) {
            return link.GetSourceNode() == sourceNode && link.GetSourcePin() == sourcePin &&
                link.GetTargetNode() == targetNode && link.GetTargetPin() == targetPin;
        });
        Invalidate();
    }

    void FluxGraph::RemoveInputLink(const uint32_t nodeId, const uint32_t pinIndex) {
        std::erase_if(m_links, [&](const FluxGraphLink& link) {
            return link.GetTargetNode() == nodeId && link.GetTargetPin() == pinIndex;
        });
        Invalidate();
    }

    void FluxGraph::RemoveOutputLink(const uint32_t nodeId, const uint32_t pinIndex) {
        std::erase_if(m_links, [&](const FluxGraphLink& link) {
            return link.GetSourceNode() == nodeId && link.GetSourcePin() == pinIndex;
        });
        Invalidate();
    }

    FluxGraphNode* FluxGraph::GetNode(const uint32_t nodeId) {
        return const_cast<FluxGraphNode*>(static_cast<const FluxGraph*>(this)->GetNode(nodeId));
    }

    const FluxGraphNode* FluxGraph::GetNode(const uint32_t nodeId) const {
        if (auto&& pIndexIt = m_nodeIndices.find(nodeId); pIndexIt != m_nodeIndices.end()) {
            const uint32_t index = pIndexIt->second;
            if (index < m_nodes.size() && m_nodes[index].GetId() == nodeId) {
                return &m_nodes[index];
            }
        }

        auto&& pIt = m_nodes.find_if([nodeId](const FluxGraphNode& node) { return node.GetId() == nodeId; });
        return pIt != m_nodes.end() ? &*pIt : nullptr;
    }

    Reflection::Value* FluxGraph::FindVariable(StringAtom name) {
        auto&& pIt = m_variables.find(name);
        return pIt != m_variables.end() ? &pIt->second : nullptr;
    }

    void FluxGraphNode::SetCallable(const FluxCallable& callable) {
        m_callableObject = callable.object;
        m_callableFunction = callable.function;
    }

    FluxCallable FluxGraphNode::GetCallable() const {
        return { m_callableObject, m_callableFunction };
    }

    bool FluxGraphNode::operator==(const FluxGraphNode &other) const {
        return m_id == other.m_id && m_type == other.m_type && m_name == other.m_name && m_position == other.m_position &&
               m_constant == other.m_constant && m_callableObject == other.m_callableObject && m_callableFunction == other.m_callableFunction &&
               m_native == other.m_native;
    }

    /// ==================================================== Домены =====================================================

    bool FluxGraph::IsNodeAllowed(const FluxGraphDomain domain, const FluxGraphNode& node) {
        const FluxGraphNodeType type = node.GetType();

        if (type == FluxGraphNodeType::Native) {
            return node.GetNative() && node.GetNative()->SupportsDomain(domain);
        }

        if (domain == FluxGraphDomain::Logic) {
            return true;
        }

        switch (type) {
            case FluxGraphNodeType::Constant:
            case FluxGraphNodeType::ReadVariable:
                return true;
            case FluxGraphNodeType::Evaluate: {
                /// чистые вычисления без объектов сцены: анимационный бэкенд исполняет их сам, на любом потоке
                static const StringAtom mathUtils = "MathUtils";
                if (node.GetCallable().object != mathUtils) {
                    return false;
                }
                auto&& pMethod = node.GetCallable().FindMethodMeta();
                return !pMethod || IsFluxScalarMethod(*pMethod);
            }
            default:
                return false;
        }
    }

    bool FluxGraph::ValidateDomain(Vector<String>* pErrors) const {
        bool isValid = true;

        auto&& validate = [&](const FluxGraph& graph, const StringAtom functionName) {
            for (auto&& node : graph.GetNodes()) {
                if (IsNodeAllowed(m_domain, node)) {
                    continue;
                }
                isValid = false;
                if (pErrors) {
                    pErrors->emplace_back(SR_FORMAT("node {} ({}){} is not allowed in {} domain",
                        node.GetId(),
                        node.GetType() == FluxGraphNodeType::Native && node.GetNative() ? node.GetNative()->GetTitle() : EnumReflector::ToStringAtom(node.GetType()),
                        functionName.empty() ? String() : SR_FORMAT(" of function \"{}\"", functionName),
                        EnumReflector::ToStringAtom(m_domain)
                    ));
                }
            }
        };

        validate(*this, StringAtom());

        for (auto&& function : m_functions) {
            if (auto&& pBody = function.GetGraph()) {
                validate(*pBody, function.GetName());
            }
        }

        return isValid;
    }

    /// =================================================== Функции =====================================================

    const FluxFunction* FluxGraph::FindFunction(const StringAtom name) const {
        auto&& pIt = m_functions.find_if([name](const FluxFunction& function) { return function.GetName() == name; });
        return pIt != m_functions.end() ? &*pIt : nullptr;
    }

    const FluxFunction* FluxGraph::FindFunctionByGraph(const FluxGraph* pBody) const {
        auto&& pIt = m_functions.find_if([pBody](const FluxFunction& function) { return function.GetGraph() == pBody; });
        return pIt != m_functions.end() ? &*pIt : nullptr;
    }

    FluxFunction& FluxGraph::AddFunction(const StringAtom name) {
        auto&& function = m_functions.emplace_back();
        function.SetName(name);

        auto&& body = *function.GetGraph();
        body.m_pOwner = this;
        body.SetDomain(m_domain);

        FluxGraphNode entry;
        entry.SetType(FluxGraphNodeType::FunctionEntry);
        const uint32_t entryId = body.AddNode(entry);

        FluxGraphNode exit;
        exit.SetType(FluxGraphNodeType::FunctionReturn);
        exit.SetPosition(SR_MATH_NS::FVector2(300.f, 0.f));
        const uint32_t exitId = body.AddNode(exit);

        FluxGraphLink link;
        link.SetSourceNode(entryId);
        link.SetTargetNode(exitId);
        body.AddLink(link);

        Invalidate();

        return function;
    }

    void FluxGraph::RemoveFunction(const StringAtom name) {
        std::erase_if(m_functions, [name](const FluxFunction& function) { return function.GetName() == name; });
        Invalidate();
    }

    /// ============================================ FluxFunction =====================================================

    FluxFunction::FluxFunction()
        : Serializable()
        , m_graph(new FluxGraph())
    { }

    FluxFunction::~FluxFunction() = default;

    FluxFunction::FluxFunction(const FluxFunction& other)
        : Serializable()
        , m_name(other.m_name)
        , m_inputs(other.m_inputs)
        , m_outputs(other.m_outputs)
        , m_graph(other.m_graph ? new FluxGraph(*other.m_graph) : new FluxGraph())
    { }

    FluxFunction& FluxFunction::operator=(const FluxFunction& other) {
        if (this != &other) {
            m_name = other.m_name;
            m_inputs = other.m_inputs;
            m_outputs = other.m_outputs;
            m_graph = other.m_graph ? new FluxGraph(*other.m_graph) : new FluxGraph();
        }
        return *this;
    }

    FluxFunction::FluxFunction(FluxFunction&& other) noexcept
        : Serializable()
        , m_name(std::move(other.m_name))
        , m_inputs(std::move(other.m_inputs))
        , m_outputs(std::move(other.m_outputs))
        , m_graph(std::move(other.m_graph))
    { }

    FluxFunction& FluxFunction::operator=(FluxFunction&& other) noexcept {
        if (this != &other) {
            m_name = std::move(other.m_name);
            m_inputs = std::move(other.m_inputs);
            m_outputs = std::move(other.m_outputs);
            m_graph = std::move(other.m_graph);
        }
        return *this;
    }

    FluxGraph* FluxFunction::GetGraph() const {
        return const_cast<FluxGraph*>(m_graph.Get());
    }

    bool FluxGraphLink::operator==(const FluxGraphLink &other) const {
        return m_sourceNode == other.m_sourceNode && m_targetNode == other.m_targetNode &&
               m_sourcePin == other.m_sourcePin && m_targetPin == other.m_targetPin;
    }
}
