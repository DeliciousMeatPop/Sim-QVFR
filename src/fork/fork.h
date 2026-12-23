// This fork's own settings: where its Sim-QVFR updates come from (FORK.md). Only the program itself is updated from
// here. The game mods keep coming from upstream's releases (launcher/mod_update.h), signed by its maintainer.
#pragma once

#include <algorithm>
#include <string>
#include <string_view>

namespace simqvfr::fork {

inline constexpr wchar_t kReleasesApiPath[] = L"/repos/DeliciousMeatPop/Sim-QVFR/releases?per_page=100";
inline constexpr wchar_t kReleasesUrl[] = L"https://github.com/DeliciousMeatPop/Sim-QVFR/releases";
inline constexpr std::string_view kDownloadPrefix = "https://github.com/DeliciousMeatPop/Sim-QVFR/releases/download/";
inline constexpr std::wstring_view kReleasePagePrefix = L"https://github.com/DeliciousMeatPop/Sim-QVFR/releases/";

// Whether an update must carry upstream's code signature. This fork's releases can't: an update is checked by its
// address (trusted_download), the SHA-256 GitHub gives for its zip, and the SHA256.txt inside.
inline constexpr bool kRequireSigned = false;

namespace detail {
// `prefix`, then a path of plain URL characters (nothing a shell or a server would read as more), no "..".
template <class C>
bool plain_url(const std::basic_string<C>& url, std::basic_string_view<C> prefix) {
    return url.size() > prefix.size() && url.size() <= 512 && url.compare(0, prefix.size(), prefix) == 0 &&
           url.find(std::basic_string<C>(2, C('.'))) == std::basic_string<C>::npos &&
           std::all_of(url.begin() + static_cast<std::ptrdiff_t>(prefix.size()), url.end(), [](C c) {
               return (c >= C('a') && c <= C('z')) || (c >= C('A') && c <= C('Z')) || (c >= C('0') && c <= C('9')) ||
                      c == C('-') || c == C('_') || c == C('.') || c == C('/') || c == C('+');
           });
}
}  // namespace detail

// The only downloads a Sim-QVFR update is installed from: this fork's. Upstream's package would replace the fork.
inline bool trusted_download(const std::string& url) {
    return detail::plain_url(url, kDownloadPrefix);
}
// One of this fork's release pages (About's Download opens it).
inline bool trusted_release_page(const std::wstring& url) {
    return detail::plain_url(url, kReleasePagePrefix);
}

}  // namespace simqvfr::fork
