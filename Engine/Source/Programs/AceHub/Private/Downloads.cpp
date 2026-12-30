#include "Window.h"

#include <chrono>
#include <functional>

namespace Ace::Hub
{
    void Window::FetchReleases()
    {
        if (Transferring())
            return;
        releaseError.clear();
        transfer.cancelled = false;
        transfer.phase = Phase::Listing;
        listing = std::async(std::launch::async, listVersions, std::ref(transfer));
        listed = true;
        SetTimer(handle, 2, 150, nullptr);
        Notify({});
    }

    void Window::Install(const Release& release)
    {
        if (Transferring())
            return;
        download = release;
        transfer.cancelled = false;
        transfer.phase = Phase::Downloading;
        transfer.received = 0;
        installing = std::async(std::launch::async,
            [sdk = release, engines = library.EnginesFolder(), fetch = downloadFile, &state = transfer] {
                return InstallRelease(sdk, engines, state, fetch);
            });
        SetTimer(handle, 2, 150, nullptr);
        Notify({});
    }

    std::wstring Window::TransferStatus() const
    {
        if (transfer.cancelled)
            return L"Cancelling...";
        if (listing.valid())
            return L"Checking GitHub Releases...";
        const auto label = L"Ace " + Display(download.version);
        switch (transfer.phase.load())
        {
        case Phase::Downloading:
            return L"Downloading " + label + L"   " + std::to_wstring(100ull * transfer.received / download.bytes) + L"%";
        case Phase::Hashing: return L"Checking SHA-256 for " + label + L"...";
        case Phase::Extracting: return L"Unpacking " + label + L"...";
        case Phase::Verifying: return L"Verifying installed files for " + label + L"...";
        default: return {};
        }
    }

    void Window::PollRelease()
    {
        using namespace std::chrono_literals;
        if (!Transferring())
            return;
        Redraw();
        const bool loading = listing.valid();
        if ((loading ? listing.wait_for(0ms) : installing.wait_for(0ms)) != std::future_status::ready)
            return;
        KillTimer(handle, 2);
        // Any previously focused or pressed row may refer to a different
        // release after a refresh. Do not let a stale click start a download.
        if (page == Page::Available)
        {
            hover = pressed = focus = {};
            zones.clear();
        }
        try
        {
            if (loading)
            {
                releases = listing.get();
                if (page == Page::Available)
                    first = 0;
                return;
            }
            const auto path = installing.get();
            const auto index = library.Register(path);
            library.Save();
            if (index == library.active)
                Refresh();
            const auto next = index != library.active ? L"Your selected engine and project links are unchanged."
                : CompilerDirectory(library).empty() ? L"Select Choose bin under Engines to set up MinGW."
                : L"Open Projects to get started.";
            Notify(L"Installed Ace " + Display(download.version) + L". " + next);
        }
        catch (const std::exception& e)
        {
            if (loading)
                releaseError = transfer.cancelled ? L"Refresh cancelled." : Display(e.what());
            Notify(transfer.cancelled ? L"Cancelled." : Display(e.what()), !transfer.cancelled);
        }
    }
}
