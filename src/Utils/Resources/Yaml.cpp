//
// Created by innerviewer on 2024-06-08.
//

#include <Utils/Resources/Yaml.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Profile/TracyContext.h>

#include <rapidyaml/src/ryml.hpp>
#include <rapidyaml/src/ryml_std.hpp>

namespace SR_UTILS_NS::Yaml {
    String Node::Name() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::Name() : node is not valid!");
            return { };
        }

        auto&& key = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id).key();
        return String(StringView(key.str, key.len));
    }

    String Node::GetValue() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::GetValue() : node is not valid!");
            return { };
        }

        auto&& node = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id);
        return String(StringView(node.val().begin(), node.val().size()));
    }

    StringView Node::GetValueView() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::GetValueView() : node is not valid!");
            return {};
        }

        auto&& node = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id);
        return StringView(node.val().begin(), node.val().size());
    }

    String Node::GetKey() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::GetKey() : node is not valid!");
            return { };
        }

        auto&& node = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id);
        return String(StringView(node.key().begin(), node.key().size()));
    }

    StringView Node::GetKeyView() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::GetKeyView() : node is not valid!");
            return {};
        }

        auto&& node = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id);
        return StringView(node.key().begin(), node.key().size());
    }

    Vector<Node> Node::GetChildren() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::GetChildren() : node is not valid!");
            return { };
        }

        Vector<Node> children;

        auto&& node = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id);
        children.reserve(node.num_children());

        for (auto&& child : node.children()) {
            children.emplace_back(Node(static_cast<void const*>(child.m_tree), child.m_id));
        }

        return children;
    }

    uint16_t Node::GetId() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::GetId() : node is not valid!");
            return { };
        }

        return m_id;
    }

    SR_NODISCARD Node Node::GetChild(StringView name) const {
        if (!IsValid() || !GetTreeImpl()) {
            return { };
        }

        auto&& node = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id);
        const ryml::csubstr key(name.c_str(), name.size());
        if (!node.has_child(key)) {
            return { };
        }

        auto&& child = node.find_child(key);
        if (!child.valid()) {
            return { };
        }

        return Node(static_cast<void const*>(child.m_tree), child.m_id);
    }

    Node Node::AppendChild(StringView name)
    {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::AppendChild() : node is not valid!");
            return { };
        }

        auto&& node = ryml::NodeRef(static_cast<ryml::Tree*>(GetTreeImpl()), m_id);
        if (!node.valid()) {
            SRHalt("Node::AppendChild() : failed to get node!");
            return { };
        }

        auto&& child = node.append_child();
        child.set_key(ryml::csubstr(name.c_str(), name.size()));
        return Node(static_cast<void*>(child.tree()), child.id());
    }

    StringView Node::NameView() const {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::NameView() : node is not valid!");
            return {};
        }

        auto&& node = ryml::ConstNodeRef(static_cast<ryml::Tree const*>(GetTreeImpl()), m_id);
        return node.key().str;
    }

    void Node::SetValue(StringView value)
    {
        if (!IsValid() || !GetTreeImpl()) {
            SRHalt("Node::SetValue() : node is not valid!");
            return;
        }

        auto&& node = ryml::NodeRef(static_cast<ryml::Tree*>(GetTreeImpl()), m_id);
        node.set_val(ryml::csubstr(value.c_str(), value.size()));
    }

    /// ---------------------------- Document ----------------------------

    struct DocumentImpl {
        DocumentImpl() = default;
        DocumentImpl(ryml::Tree tree)
            : m_tree(std::move(tree))
        { }
        ryml::Tree m_tree;
    };

    Document::~Document() {
        if (m_pImpl) {
            delete static_cast<DocumentImpl*>(m_pImpl);
            m_pImpl = nullptr;
        }
    }

    Document::Document(Document&& document) noexcept
        : m_pImpl(std::exchange(document.m_pImpl, {}))
        , m_path(std::exchange(document.m_path, {}))
    { }

    Document& Document::operator=(Document&& document) noexcept {
        m_pImpl = std::exchange(document.m_pImpl, {});
        m_path = std::exchange(document.m_path, {});
        return *this;
    }

    Document Document::Empty() {
        return Document();
    }

    Document Document::New() {
        Document yaml = Document();
        yaml.m_pImpl = new DocumentImpl();
        return yaml;
    }

    Node Document::AppendChild(StringView name) {
        if (!IsValid()) {
            SRHalt("Document::AppendChild() : document is not valid!");
            return { };
        }

        auto&& tree = static_cast<DocumentImpl*>(m_pImpl)->m_tree;
        auto&& nodeId = tree.append_child(tree.root_id());
        tree.get(nodeId)->m_key.scalar.assign(name.c_str(), name.size());
        auto&& ref = tree.ref(nodeId);
        return Node(static_cast<void*>(ref.tree()), ref.id());
    }

    Document Document::Load(const Path& path) {
        SR_TRACY_ZONE;
        SR_TRACY_TEXT_N("Path", path.ToStringRef());

        SR_UTILS_NS::String contents;
        if (!SR_UTILS_NS::FileSystem::ReadFile(path, contents)) {
            SR_ERROR("Document::Load() : failed to open document!\n\tPath: {}", path);
            return { };
        }
        Document yaml = Document::New();

        if (contents.empty()) {
            SR_ERROR("Document::Load() : failed to read YAML contents!\n\tPath: {}", path);
            return { };
        }

        ryml::Tree tree = ryml::parse_in_arena(ryml::csubstr(contents.data(), contents.size()));
        if (tree.empty()) {
            SR_ERROR("ThreadsWorker::Load() : failed to parse file \"{}\"", path.ToStringRef());
            return Empty();
        }

        yaml.m_pImpl = new DocumentImpl(std::move(tree));
        yaml.m_path = std::move(path.ToString());

        return yaml;
    }

    bool Document::Save(const SR_UTILS_NS::Path& path) const {
        auto&& file = VFS::Instance().OpenFile(path, FileMode::Write);
        if (!file) {
            SR_ERROR("Document::Save() : failed to open file!\n\tPath: {}", path);
            return false;
        }

        if (m_pImpl) {
            auto&& arena = static_cast<DocumentImpl*>(m_pImpl)->m_tree.m_arena;
            file.Write(arena.data(), arena.size());
        }
        return true;
    }

    SR_NODISCARD Node Document::GetRoot() const {
        if (!IsValid()) {
            SRHalt("Document::GetRoot() : document is not valid!");
            return Node();
        }

        ryml::ConstNodeRef root = static_cast<DocumentImpl*>(m_pImpl)->m_tree.crootref();
        if (!root.valid()) {
            SRHalt("Document::GetRoot() : failed to get root node from file!");
            return { };
        }

        return Node(static_cast<void const*>(root.m_tree), root.m_id);
    }

    Node Document::GetRoot() {
        if (!IsValid()) {
            SRHalt("Document::GetRoot() : document is not valid!");
            return Node();
        }

        ryml::NodeRef root = static_cast<DocumentImpl*>(m_pImpl)->m_tree.rootref();
        root |= ryml::MAP;

        if (!root.valid()) {
            SRHalt("Document::GetRoot() : failed to get root node from file!");
            return { };
        }

        return Node(static_cast<void*>(root.tree()), root.id());
    }

    String Document::Dump() const {
        if (!IsValid()) {
            SRHalt("Document::Dump() : document is not valid!");
            return {};
        }

        auto&& arena = static_cast<DocumentImpl*>(m_pImpl)->m_tree.m_arena;
        return String(arena.data(), static_cast<SizeType>(arena.size()), nullptr);
    }
}
