/**
 * @file    channel.cpp
 * @brief   控制面通道实现
 * @version 0.4.0
 * @date    2026-11-26
 */
#include <ldesk/ipc/channel.h>

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace ldesk
{
namespace ipc
{

Channel::Channel(int fd) : m_fd(fd) {}

Channel::~Channel()
{
    close();
}

void Channel::attach(int fd)
{
    close();
    m_fd = fd;
}

void Channel::close()
{
    if (m_fd >= 0)
    {
        ::close(m_fd);
        m_fd = -1;
    }
}

bool Channel::send(MsgType type, const void *payload, size_t size,
                   uint32_t seq, int fd_to_send)
{
    if (m_fd < 0 || size > kMaxPayload)
    {
        return false;
    }

    Header header = {};
    header.type = (uint16_t)type;
    header.flags = (fd_to_send >= 0) ? kFlagFd : 0;
    header.size = (uint32_t)size;
    header.seq = seq;
    header.reserved = 0;

    struct iovec iov[2] = {};
    iov[0].iov_base = &header;
    iov[0].iov_len = sizeof(header);
    iov[1].iov_base = const_cast<void *>(payload);
    iov[1].iov_len = size;

    char control[CMSG_SPACE(sizeof(int))] = {};
    struct msghdr msg = {};
    msg.msg_iov = iov;
    msg.msg_iovlen = 2;

    if (fd_to_send >= 0)
    {
        msg.msg_control = control;
        msg.msg_controllen = sizeof(control);
        struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg);
        cmsg->cmsg_level = SOL_SOCKET;
        cmsg->cmsg_type = SCM_RIGHTS;
        cmsg->cmsg_len = CMSG_LEN(sizeof(int));
        int fd_copy = fd_to_send;
        memcpy(CMSG_DATA(cmsg), &fd_copy, sizeof(fd_copy));
    }

    const ssize_t sent = sendmsg(m_fd, &msg, MSG_NOSIGNAL);
    return sent == (ssize_t)(sizeof(header) + size);
}

int Channel::recv(Message &out, int timeout_ms)
{
    if (m_fd < 0)
    {
        return -1;
    }

    if (timeout_ms != -1)
    {
        struct pollfd pfd = {};
        pfd.fd = m_fd;
        pfd.events = POLLIN;
        const int ready = ::poll(&pfd, 1, timeout_ms);
        if (ready <= 0)
        {
            return 0;
        }
    }

    Header header = {};
    std::vector<uint8_t> payload(kMaxPayload);
    struct iovec iov[2] = {};
    iov[0].iov_base = &header;
    iov[0].iov_len = sizeof(header);
    iov[1].iov_base = payload.data();
    iov[1].iov_len = payload.size();

    char control[CMSG_SPACE(sizeof(int) * 4)] = {};
    struct msghdr msg = {};
    msg.msg_iov = iov;
    msg.msg_iovlen = 2;
    msg.msg_control = control;
    msg.msg_controllen = sizeof(control);

    const ssize_t received = recvmsg(m_fd, &msg, MSG_CMSG_CLOEXEC);
    if (received <= 0)
    {
        return -1;
    }
    if ((msg.msg_flags & MSG_TRUNC) != 0 ||
        (size_t)received < sizeof(header) ||
        header.size > kMaxPayload ||
        (size_t)received != sizeof(header) + header.size)
    {
        return -1;
    }

    /* 只接受一个随消息传递的 fd,多余的直接关闭 */
    int got_fd = -1;
    for (struct cmsghdr *cmsg = CMSG_FIRSTHDR(&msg); cmsg != nullptr;
         cmsg = CMSG_NXTHDR(&msg, cmsg))
    {
        if (cmsg->cmsg_level != SOL_SOCKET || cmsg->cmsg_type != SCM_RIGHTS)
        {
            continue;
        }
        const size_t count = (cmsg->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        for (size_t idx = 0; idx < count; idx++)
        {
            int fd = -1;
            memcpy(&fd, CMSG_DATA(cmsg) + idx * sizeof(int), sizeof(fd));
            if (got_fd < 0)
            {
                got_fd = fd;
            }
            else
            {
                ::close(fd);
            }
        }
    }

    out.header = header;
    out.payload.assign(payload.begin(), payload.begin() + header.size);
    out.fd = got_fd;
    return 1;
}

} /* namespace ipc */
} /* namespace ldesk */
