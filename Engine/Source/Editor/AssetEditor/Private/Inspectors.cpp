#include <AssetEditor/Inspectors.h>
#include <AssetEditor/Types.h>

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace Ace::Edit::AssetsUI
{
    Inspectors::Inspectors()
    {
        Add({"ace.texture", "Texture", Subject::Texture, DescribeTexture});
    }

    void Inspectors::Add(Inspector provider)
    {
        if (provider.key.empty() || provider.key.size() > 96 || provider.name.empty() || provider.name.size() > 48 ||
            !provider.describe || !std::ranges::all_of(provider.key, [](unsigned char ch) {
                return std::isalnum(ch) || ch == '.' || ch == '_' || ch == '-';
            }))
            throw std::invalid_argument("Provide a unique inspector key, display name and description callback");
        if (std::ranges::any_of(providers, [&](const auto& other) { return Fold(other.key) == Fold(provider.key); }))
            throw std::invalid_argument("Duplicate asset inspector " + provider.key);
        providers.push_back(std::move(provider));
    }

    const Inspector& Inspectors::At(const std::string& key) const
    {
        const auto it = std::ranges::find(providers, key, &Inspector::key);
        if (it == providers.end())
            throw std::invalid_argument("Unknown asset inspector " + key);
        return *it;
    }

    std::vector<std::string> Inspectors::Keys(Subject subject) const
    {
        std::vector<std::string> keys;
        for (const auto& provider : providers)
            if (provider.subject == subject)
                keys.push_back(provider.key);
        return keys;
    }

    Panel Inspectors::Build(const std::string& key, const Snapshot& snapshot) const
    {
        const auto& provider = At(key);
        if (snapshot.subject != provider.subject)
            throw std::invalid_argument("Inspector does not support this asset");
        auto result = provider.describe(snapshot);
        if (result.size() > 4096)
            throw std::invalid_argument("Inspector has too many rows");
        for (const auto& row : result)
        {
            const auto* group = std::get_if<Controls>(&row);
            if (!group)
                continue;
            if (group->buttons.empty() || group->buttons.size() > 3)
                throw std::invalid_argument("Expected one to three preview buttons in a row");
            for (const auto& button : group->buttons)
            {
                if (!button.enabled)
                    continue;
                if (button.request == Preview::Frame)
                    continue;
                const auto mesh = button.request == Preview::SelectSlot || button.request == Preview::Isolate;
                if (mesh != (snapshot.subject == Subject::Mesh) ||
                    (button.request == Preview::SelectSlot && button.value >= snapshot.slots.size()) ||
                    (button.request == Preview::Mip && button.value > std::size_t(snapshot.lastMip)))
                    throw std::invalid_argument("Invalid inspector preview request");
            }
        }
        return result;
    }
}
