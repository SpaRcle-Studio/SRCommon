//
// Created by Monika on 08.01.2022.
//

#include <Utils/CommandManager/CmdManager.h>
#include <Utils/Profile/TracyContext.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/Types/LockGuard.h>

namespace SR_UTILS_NS {
    CmdManager::~CmdManager() {
        Close();
    }

    bool CmdManager::Execute(ReversibleCommand *cmd, bool store) {
        SR_TRACY_ZONE;

        if (m_historyPC != UINT32_MAX) {
            /// если следущая команада будет перезаписывать историю,
            /// например когда мы отменили действия, и пытаемся сделать что-то другое,
            /// то нум нужно затереть все отмененные изменения,
            /// это нельзя делать сразу, так как мы можем вернуть изменения без перезаписи
            uint32_t deleted = 0;
            while (m_history.size() - 1 != m_historyPC) {
                auto&& pIt = std::prev(m_history.end());
                delete *pIt;
                m_history.erase(pIt);
                deleted++;
            }
            if (deleted > 0) {
                SR_LOG("CmdManager::Execute() : deleted {} commands from history...", deleted);
            }
        }

        m_history.emplace_back(cmd);
        ++m_historyPC;

        /// если происходит переполнение истории,
        /// то нужно удалить самый первый элемент
        if (m_historyPC >= m_maxHistorySize) {
            SR_LOG("CmdManager::Execute() : history overflow, deleting the oldest command...");
            auto&& pIt = m_history.begin();
            delete *pIt;
            m_history.erase(pIt);
            --m_historyPC;
        }

        SRAssert2(m_historyPC < m_history.size(), "Invalid history PC!");

        m_lastCmdName = cmd->GetName();
        if (store) {
            return true;
        }
        return cmd->Redo();
    }

    bool CmdManager::DoCmd(const Cmd& cmd) {
        SR_TRACY_ZONE;

        switch (cmd.m_type) {
            case CmdType::Redo: {
                if ((m_historyPC >= (m_history.size() - 1) && m_historyPC != UINT32_MAX) || m_history.empty()) {
                    SR_INFO("CmdManager::DoCmd() : have no commands to redo!");
                    return true;
                }

                auto&& pNextCmp = m_history[++m_historyPC];
                m_lastCmdName = pNextCmp->GetName();

                SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_ON_COMMAND_REDO_ID);
                return pNextCmp->Redo();
            }
            case CmdType::Undo: {
                if (m_history.empty() || m_historyPC == UINT32_MAX) {
                    SR_INFO("CmdManager::DoCmd() : have no commands to undo!");
                    return true;
                }

                if (m_historyPC >= m_history.size()) {
                    SRHalt("Invalid history PC!");
                    return false;
                }

                auto&& pPrevCmd = m_history[m_historyPC];

                --m_historyPC;
                m_lastCmdName = pPrevCmd->GetName();

                SR_UTILS_NS::Broadcaster::Instance().Broadcast(SR_UTILS_NS::Events::EVENT_ON_COMMAND_UNDO_ID);
                return pPrevCmd->Undo();
            }
            case CmdType::Execute: {
                return Execute(cmd.m_cmd, false);
            }
            case CmdType::Store: {
                return Execute(cmd.m_cmd, true);
            }
            default:
                SRHalt("Unknown command type!");
                return false;
        }
    }

    bool CmdManager::Execute(ReversibleCommand *cmd, SyncType sync) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        if (m_historyPC != UINT32_MAX) {
            for (SizeType PC = m_history.size() - 1; PC > m_historyPC; --PC) {
                SR_SAFE_DELETE_PTR(m_history[PC])
            }

            m_history.resize(m_historyPC + 1);
        }
        else {
            for (auto&& pCommand : m_history) {
                SR_SAFE_DELETE_PTR(pCommand)
            }

            m_history.clear();
        }

        return ExecuteImpl(cmd, sync);
    }

    void CmdManager::Store(ReversibleCommand *cmd) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        if (m_historyPC != UINT32_MAX) {
            for (SizeType PC = m_history.size() - 1; PC > m_historyPC; --PC) {
                SR_SAFE_DELETE_PTR(m_history[PC])
            }

            m_history.resize(m_historyPC + 1);
        }
        else {
            for (auto&& pCommand : m_history) {
                SR_SAFE_DELETE_PTR(pCommand)
            }

            m_history.clear();
        }

        m_commands.push_back({cmd, CmdType::Store});
    }

    void CmdManager::Update() {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        while (!m_commands.empty()) {
            /// The command may add new ones to the queue
            const Cmd command = m_commands.front();
            SRVerifyFalse2(!DoCmd(command), "Failed to execute command!");
            m_commands.pop_front();
        }
    }

    bool CmdManager::Close() {
        SR_INFO("CmdManager::Close() : close the command manager...");
        Clear();
        return true;
    }

    bool CmdManager::ExecuteImpl(ReversibleCommand *cmd, SyncType sync) {
        SR_TRACY_ZONE;

        bool result = false;

        switch (sync) {
            case SyncType::Async: {
                m_commands.push_back({cmd, CmdType::Execute});
                result = true;
                break;
            }
            case SyncType::Sync: {
                while (!m_commands.empty()) {
                    // TODO: check result
                    const Cmd command = m_commands.front();
                    DoCmd(command);
                    m_commands.pop_front();
                }

                result = DoCmd({cmd, CmdType::Execute});
                break;
            }
            case SyncType::Force:
                /// команду не нужно сохранять в историю,
                /// так как она выполнилась ни синхронно,
                /// ни асинхронно, следовательно она нарушит историю,
                /// поэтому отменить ее нельзя
                result = cmd->Redo();
                delete cmd;
                break;
            default: SRAssert(false);
                break;
        }

        return result;
    }

    void CmdManager::Clear() {
        SR_LOCK_GUARD;

        for (auto&& command : m_commands) {
            m_history.emplace_back(command.m_cmd);
        }
        m_commands.clear();

        for (auto&& pCommand : m_history) {
            SR_SAFE_DELETE_PTR(pCommand)
        }

        m_history.clear();
        m_historyPC = UINT32_MAX;
    }

    bool CmdManager::Redo() {
        SR_LOCK_GUARD;

        m_commands.push_back({ nullptr, CmdType::Redo });

        return true;
    }

    bool CmdManager::Cancel() {
        SR_LOCK_GUARD;

        m_commands.push_back({ nullptr, CmdType::Undo });

        return true;
    }

    const String& CmdManager::GetLastCmdName() const {
        SR_LOCK_GUARD;
        return m_lastCmdName;
    }

    void CmdManager::SetMaxHistorySize(uint32_t size) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;

        m_maxHistorySize = SR_CLAMP(size, 1u, SR_UINT32_MAX);

        while (m_history.size() > m_maxHistorySize) {
            delete m_history.front();
            m_history.erase(m_history.begin());
        }
    }

    uint32_t CmdManager::GetMaxHistorySize() const {
        SR_LOCK_GUARD;
        return m_maxHistorySize;
    }

    uint32_t CmdManager::GetHistorySize() const {
        SR_LOCK_GUARD;
        return static_cast<uint32_t>(m_history.size());
    }

    uint32_t CmdManager::GetHistoryPC() const {
        SR_LOCK_GUARD;
        return m_historyPC;
    }
}