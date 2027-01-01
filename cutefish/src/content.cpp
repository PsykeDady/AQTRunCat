#include "content.h"

#include "base/json.h"

#include <cerrno>
#include <cstdint>
#include <fcntl.h>
#include <sys/epoll.h>
#include <unistd.h>

using cutefish::base::json::Value;

namespace {

std::string fromBase64(const std::string &text)
{
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string bytes;
    uint32_t bits = 0;
    int count = 0;
    for (const char c : text) {
        const size_t value = alphabet.find(c);
        if (value == std::string_view::npos)
            break; // padding
        bits = bits << 6 | uint32_t(value);
        count += 6;
        if (count >= 8) {
            count -= 8;
            bytes.push_back(char(bits >> count & 0xff));
        }
    }
    return bytes;
}

} // namespace

std::optional<BarContent> BarContent::parse(std::string_view line)
{
    const auto value = Value::parse(line);
    if (!value || !value->isObject())
        return std::nullopt;
    BarContent content;
    content.toolTip = (*value)["toolTip"].toString();
    for (const Value &metric : (*value)["metrics"].toArray()) {
        content.metrics.push_back({metric["caption"].toString(), metric["text"].toString(),
                                   fromBase64(metric["icon"].toString()), metric["toolTip"].toString()});
    }
    return content;
}

ContentReader::ContentReader(cutefish::base::EventLoop &loop)
    : m_loop(loop)
{
    ::fcntl(STDIN_FILENO, F_SETFL, ::fcntl(STDIN_FILENO, F_GETFL) | O_NONBLOCK);
    m_watch = m_loop.watch(STDIN_FILENO, EPOLLIN, [this](uint32_t) { read(); });
}

ContentReader::~ContentReader()
{
    m_loop.unwatch(m_watch);
}

void ContentReader::read()
{
    char chunk[4096];
    ssize_t count;
    while ((count = ::read(STDIN_FILENO, chunk, sizeof chunk)) > 0)
        m_buffer.append(chunk, size_t(count));
    const bool closed = count == 0 || (errno != EAGAIN && errno != EINTR);

    // Only the last complete line matters: each holds everything.
    const size_t end = m_buffer.rfind('\n');
    if (end != std::string::npos) {
        const size_t previous = end == 0 ? std::string::npos : m_buffer.rfind('\n', end - 1);
        const size_t begin = previous == std::string::npos ? 0 : previous + 1;
        const auto content = BarContent::parse(std::string_view(m_buffer).substr(begin, end - begin));
        m_buffer.erase(0, end + 1);
        if (content)
            onContent(*content);
    }
    if (closed) {
        m_loop.unwatch(m_watch);
        m_watch = 0;
        onClosed();
    }
}
