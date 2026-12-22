#pragma once

#include "Executor.h"

namespace Ace::Build
{
    // An installation is immutable. Project associations and all generated
    // build state live beside the external project.
    void SelectEngine(Options& options, const std::string& action, bool explicitRoot);
    void Install(const Options& options);
    void VerifyInstallation(const fs::path& directory);
    void Associate(const Request& request);
    void CopyExample(const Options& options);
    void UpgradeProject(const Options& options);
    void Scaffold(const Options& options, const std::string& action);
    std::string ReadText(const fs::path& file);
    void SetField(std::string& data, const std::string& name, const std::string& encoded);

    fs::path Reserve(const fs::path& destination);
    void CopyTree(const fs::path& source, const fs::path& output);
    void CopyRuntimeNotices(const fs::path& output);
}
