//
// Created by Monika on 08.09.2026.
//

#include <Utils/Network/GitHubDownloader.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Common/LexicalCast.h>
#include <Utils/Common/CLIManager.h>
#include <Utils/Resources/ResourceManager.h>
#include <Utils/FileSystem/VFS.h>
#include <Utils/Serialization/JsonValue.h>

namespace SR_NETWORK_NS {
    bool GitHubRepo::IsValid() const {
        return !owner.empty() && !repo.empty();
    }

    GitHubRepo GitHubRepo::Parse(String url) {
        constexpr StringView https = "https://";
        constexpr StringView http  = "http://";

        if (url.starts_with(https))
            url.erase(0, https.size());
        else if (url.starts_with(http))
            url.erase(0, http.size());

        if (url.starts_with("www."))
            url.erase(0, 4);

        constexpr StringView github = "github.com/";
        if (!url.starts_with(github))
            return {};

        url.erase(0, github.size());

        const size_t ownerEnd = url.find('/');

        if (ownerEnd == String::npos || ownerEnd == 0)
            return {};

        String owner = url.substr(0, ownerEnd);

        const size_t repoStart = ownerEnd + 1;
        if (repoStart >= url.size())
            return {};

        const size_t repoEnd = url.find_first_of("/?#", repoStart);
        String repo = url.substr(
            repoStart,
            repoEnd == String::npos ? String::npos : repoEnd - repoStart
        );

        constexpr StringView gitSuffix = ".git";
        if (repo.ends_with(gitSuffix))
            repo.erase(repo.size() - gitSuffix.size());

        if (repo.empty())
            return {};

        return { std::move(owner), std::move(repo) };
    }

    GitHubDownloader::GitHubDownloader(StringView url)
        : m_url(url)
    {
        m_repo = GitHubRepo::Parse(url);
        m_pClient = CreateHTTPClient();
        if (!m_pClient) {
            SRHalt("GitHubDownloader::GitHubDownloader() : failed to create HTTP client!");
            return;
        }
        if (auto&& token = SR_UTILS_NS::CLIManager::Instance().GetOptionValue(CLIOptions::GitHubAuthToken)) {
            m_token = token.value();
            SR_INFO("GitHubDownloader::GitHubDownloader() : GitHub auth token provided.");
        }
        else {
            SR_INFO("GitHubDownloader::GitHubDownloader() : GitHub auth token not provided! Rate limits may apply.");
        }
    }

    const Vector<String>& GitHubDownloader::GetBranches() const {
        SR_TRACY_ZONE;

        if (!m_branches.empty()) {
            return m_branches;
        }

        SR_NETWORK_NS::HTTPRequest request {
            .method = SR_NETWORK_NS::HTTPMethod::GET,
            .url = "https://api.github.com/repos/{}/{}/branches"_format(m_repo.owner, m_repo.repo),
            .headers = {
                { "Accept", "application/vnd.github+json" },
                { "User-Agent", SR_PLATFORM_NS::GetApplicationName() }
            }
        };

        if (!m_token.empty()) {
            request.headers.emplace_back("Authorization", "Bearer {}"_format(m_token));
        }

        m_responseBody.clear();
        SR_NETWORK_NS::HTTPResponse response;
        const bool success = m_pClient->Send(request, response, [this](std::span<const std::byte> data) {
            m_responseBody.append(reinterpret_cast<const char*>(data.data()), data.size());
            return true;
        });

        if (!success || response.statusCode != 200) {
            SR_ERROR("GitHubDownloader::GetBranches() : failed to get branches! Status code: {}\n\tURL: {}", response.statusCode, request.url);
            return m_branches;
        }

        try {
            if (auto json = JsonValue::ParseString(m_responseBody.view())) {
                for (const auto& branch : json->View()) {
                    if (branch.Contains("name")) {
                        m_branches.emplace_back(branch["name"].GetString());
                    }
                }
            }
            else {
                SR_ERROR("GitHubDownloader::GetBranches() : failed to parse JSON response!");
            }
        }
        catch (const std::exception& e) {
            SR_ERROR("GitHubDownloader::GetBranches() : failed to parse JSON response! Error: {}", e.what());
        }

        return m_branches;
    }

    StringView GitHubDownloader::GetDefaultBranch() const {
        SR_TRACY_ZONE;

        if (!m_defaultBranch.empty()) {
            return m_defaultBranch;
        }

        SR_NETWORK_NS::HTTPRequest request {
            .method = SR_NETWORK_NS::HTTPMethod::GET,
            .url = "https://api.github.com/repos/{}/{}"_format(m_repo.owner, m_repo.repo),
            .headers = {
                { "Accept", "application/vnd.github+json" },
                { "User-Agent", SR_PLATFORM_NS::GetApplicationName() }
            }
        };

        if (!m_token.empty()) {
            request.headers.emplace_back("Authorization", "Bearer {}"_format(m_token));
        }

        m_responseBody.clear();

        SR_NETWORK_NS::HTTPResponse response;
        const bool success = m_pClient->Send(request, response, [this](std::span<const std::byte> data) {
            m_responseBody.append(reinterpret_cast<const char*>(data.data()), data.size());
            return true;
        });

        if (!success || response.statusCode != 200) {
            SR_ERROR("GitHubDownloader::GetDefaultBranch() : failed to get repository! Status code: {}\n\tURL: {}", response.statusCode, request.url);
            return {};
        }

        try {
            if (const auto json = JsonValue::ParseString(m_responseBody.view())) {
                if (json->View().Has("default_branch")) {
                    m_defaultBranch = json->View().Get("default_branch").GetString();
                }
            }
            else {
                SR_ERROR("GitHubDownloader::GetDefaultBranch() : failed to parse JSON response!");
            }
        }
        catch (const std::exception& e) {
            SR_ERROR("GitHubDownloader::GetDefaultBranch() : failed to parse JSON response! Error: {}", e.what());
        }

        return m_defaultBranch;
    }

    const GitHubRepo& GitHubDownloader::GetRepo() const {
        return m_repo;
    }

    bool GitHubDownloader::DownloadFile(StringView path, String& outData, StringView branch) const {
        SR_TRACY_ZONE;

        outData.clear();

        if (path.empty()) {
            SR_ERROR("GitHubDownloader::DownloadFile() : path is empty!");
            return false;
        }

        if (branch.empty()) {
            branch = GetDefaultBranch();
            if (branch.empty()) {
                SR_ERROR("GitHubDownloader::DownloadFile() : default branch is empty!");
                return false;
            }
        }

        SR_NETWORK_NS::HTTPRequest request {
            .method = SR_NETWORK_NS::HTTPMethod::GET,
            .url = "https://raw.githubusercontent.com/{}/{}/{}/{}"_format(m_repo.owner, m_repo.repo, branch, path),
            .headers = {
                { "Accept", "application/vnd.github.raw" },
                { "User-Agent", SR_PLATFORM_NS::GetApplicationName() }
            }
        };

        if (!m_token.empty()) {
            request.headers.emplace_back("Authorization", "Bearer {}"_format(m_token));
        }

        SR_NETWORK_NS::HTTPResponse response;
        const bool success = m_pClient->Send(request, response, [&outData](std::span<const std::byte> data) {
            outData.append(reinterpret_cast<const char*>(data.data()), static_cast<SizeType>(data.size()));
            return true;
        });

        if (!success || response.statusCode != 200) {
            SR_ERROR("GitHubDownloader::DownloadFile() : failed to download file \"{}\"! Status code: {}\n\tURL: {}", path, response.statusCode, request.url);
            outData.clear();
            return false;
        }

        return true;
    }

    const GitHubDownloader::Tree& GitHubDownloader::GetTree(StringView branch) const {
        SR_TRACY_ZONE;

        if (!m_tree.empty()) {
            return m_tree;
        }

        if (branch.empty()) {
            branch = GetDefaultBranch();
            if (branch.empty()) {
                SR_ERROR("GitHubDownloader::GetTree() : default branch is empty!");
                return m_tree;
            }
        }

        SR_NETWORK_NS::HTTPRequest request {
            .method = SR_NETWORK_NS::HTTPMethod::GET,
            .url = "https://api.github.com/repos/{}/{}/git/trees/{}?recursive=1"_format(m_repo.owner, m_repo.repo, branch),
            .headers = {
                { "Accept", "application/vnd.github+json" },
                { "User-Agent", SR_PLATFORM_NS::GetApplicationName() }
            }
        };

        if (!m_token.empty()) {
            request.headers.emplace_back("Authorization", "Bearer {}"_format(m_token));
        }

        m_responseBody.clear();
        SR_NETWORK_NS::HTTPResponse response;
        const bool success = m_pClient->Send(request, response,[this](std::span<const std::byte> data) {
            m_responseBody.append(reinterpret_cast<const char*>(data.data()), data.size());
            return true;
        });

        if (!success || response.statusCode != 200) {
            SR_ERROR("GitHubDownloader::GetTree() : failed to get repository tree! Status code: {}\n\tURL: {}", response.statusCode, request.url);
            return m_tree;
        }

        try {
            const auto json = JsonValue::ParseString(m_responseBody.view());
            if (!json) {
                SR_ERROR("GitHubDownloader::GetTree() : failed to parse JSON response!");
                return m_tree;
            }

            JsonValueView view = json->View();

            if (!view.Contains("tree") || !view["tree"].IsArray()) {
                SR_ERROR("GitHubDownloader::GetTree() : invalid GitHub tree response!");
                return m_tree;
            }

            for (const auto& entry : view["tree"]) {
                if (!entry.Contains("type") || !entry.Contains("path") || !entry.Contains("sha") || !entry.Contains("mode")) {
                    continue;
                }

                GitHubEntryInfo info;

                info.sha = entry["sha"].GetString();
                info.mode = LexicalCast<uint32_t>(entry["mode"].GetString());
                StringView type = entry["type"].GetString();

                if (type == "blob") {
                    info.type = GitHubEntryType::Blob;
                }
                else if (type == "tree") {
                    info.type = GitHubEntryType::Tree;
                }
                else if (type == "commit") {
                    info.type = GitHubEntryType::Commit;
                }
                else {
                    info.type = GitHubEntryType::Unknown;
                }

                if (entry.Contains("size") && !entry["size"].IsNull()) {
                    info.size = entry["size"].GetInt();
                }

                m_tree.emplace(entry["path"].GetString(), std::move(info));
            }
        }
        catch (const std::exception& e) {
            SR_ERROR("GitHubDownloader::GetTree() : failed to parse JSON response! Error: {}", e.what());
        }

        return m_tree;
    }

    static bool ResolveGitExecutablePath(Path& gitPath) {
    #ifdef SR_WIN32
        constexpr StringView gitName = "git2.exe";
    #else
        constexpr StringView gitName = "git2";
    #endif
        static std::mutex extractMutex;
        static Path extractedPath;

        std::lock_guard lock(extractMutex);

        if (!extractedPath.empty()) {
            gitPath = extractedPath;
            return true;
        }

    #ifndef SR_WIN32
        if (system("git --version > /dev/null 2>&1") == 0) {
            extractedPath = "git";
            gitPath = extractedPath;
            return true;
        }

        SR_WARN("GitHubDownloader::ResolveGitExecutablePath() : system git is not found, using bundled \"{}\"...", gitName);
    #endif

        gitPath = CoreResLoader::GetResPath().Concat("Engine/Utilities").Concat(gitName);
        if (SR_UTILS_NS::VFS::Instance().ResolvePath(gitPath, SR_UTILS_NS::FileMode::Read, false)) {
            extractedPath = gitPath;
            return true;
        }

        /// в упакованной сборке утилита лежит только во встроенном архиве ресурсов, а запустить можно лишь файл на диске
        const Path sourcePath = CoreResLoader::GetResPath().Concat("Engine/Utilities").Concat(gitName);
        const Path cacheFolder = CoreResLoader::GetCachePath().Concat("Utilities");
        Path cachedPath = cacheFolder.Concat(gitName);

        if (!SR_UTILS_NS::VFS::Instance().CreateDirectories(cacheFolder.ToStringView()) ||
            !SR_UTILS_NS::VFS::Instance().Copy(sourcePath.ToStringView(), cachedPath.ToStringView()) ||
            !SR_UTILS_NS::VFS::Instance().ResolvePath(cachedPath, SR_UTILS_NS::FileMode::Read) ||
            !SR_PLATFORM_NS::SetExecutablePermission(cachedPath)
        ) {
            SR_ERROR("GitHubDownloader::ResolveGitExecutablePath() : failed to find or extract \"{}\"!", sourcePath);
            gitPath.clear();
            return false;
        }

        extractedPath = cachedPath;
        gitPath = cachedPath;
        return true;
    }

    bool GitHubDownloader::CloneRepo(GitHubCloneContext context, StringView targetFolder) {
        Path gitPath;
        if (!ResolveGitExecutablePath(gitPath)) {
            return false;
        }

        if (targetFolder.empty()) {
            SR_ERROR("GitHubDownloader::CloneRepo() : target folder is empty!");
            return false;
        }

        String branch = context.branch.empty() ? String() : " -b {} "_format(context.branch);
        auto&& command = "\"{}\" clone {} \"{}\" {} --depth {}"_format(gitPath, context.url, targetFolder, branch, context.depth);
    #ifdef SR_WIN32
        /// cmd.exe снимает внешние кавычки, если строка начинается с кавычки и содержит их больше двух
        command = "\"" + command + "\"";
    #endif
        SR_SYSTEM_LOG("GitHubDownloader::CloneRepo() : cloning repository...\n\tCommand: " + command);

        const int32_t result = system(command.c_str());
        if (result != 0) {
            SR_ERROR("GitHubDownloader::CloneRepo() : git exited with code {}!", result);
            return false;
        }

        return true;
    }

    bool GitHubDownloader::PullRepo(StringView targetFolder, bool autoStash) {
    #ifdef SR_WIN32
        auto&& gitPath = CoreResLoader::GetResPath().Concat("Engine/Utilities/git2.exe");
    #else
        auto&& gitPath = CoreResLoader::GetResPath().Concat("Engine/Utilities/git2");
    #endif
        SR_UTILS_NS::VFS::Instance().ResolvePath(gitPath, SR_UTILS_NS::FileMode::Read);

        StringView autoStashStr = autoStash ? " --autostash" : " ";

    #ifdef SR_WIN32
        auto&& command = "{}: && cd {} && git pull -r {}"_format(targetFolder[0], targetFolder, autoStashStr);
    #else
        auto&& command = "cd {} && git pull -r {}"_format(targetFolder, autoStashStr);
    #endif
        SR_SYSTEM_LOG("GitHubDownloader::PullRepo() : pulling repository...\n\tCommand: " + command);
        system(command.c_str());
        return true;
    }

    bool GitHubDownloader::CloneOrPullRepo(GitHubCloneContext cloneContext, StringView targetFolder, bool autoStash) {
        return Path(targetFolder).IsDir() ? PullRepo(targetFolder, autoStash) : CloneRepo(cloneContext, targetFolder);
    }
}
