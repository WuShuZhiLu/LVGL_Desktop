/**
 * @file    channel.h
 * @brief   Shell ↔ app-host 控制面消息通道
 * @note    AF_UNIX SOCK_SEQPACKET;Header + 定长 payload;
 *          fd 通过 SCM_RIGHTS 随消息传递,接收端自动加 CLOEXEC
 * @version 0.4.0
 * @date    2026-11-26
 */
#ifndef LDESK_IPC_CHANNEL_H
#define LDESK_IPC_CHANNEL_H

#include <ldesk/ipc/protocol.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ldesk
{
namespace ipc
{

/**
 * @brief 一条已解码的消息
 */
struct Message
{
    Header header;
    std::vector<uint8_t> payload;
    int fd = -1; ///< 收到的 fd,调用方负责 close();无 fd 时为 -1
    Message() : header{} {}
};

/**
 * @brief SOCK_SEQPACKET 通道封装
 */
class Channel
{
public:
    explicit Channel(int fd = -1);
    ~Channel();

    Channel(const Channel &) = delete;
    Channel &operator=(const Channel &) = delete;

    void attach(int fd);
    int fd() const { return m_fd; }
    void close();

    /**
     * @brief  发送一条消息
     * @param  type       消息类型
     * @param  payload    payload 指针
     * @param  size       payload 字节数
     * @param  seq        序号
     * @param  fd_to_send 随消息传递的 fd,-1 表示不传
     * @return true 成功
     */
    bool send(MsgType type, const void *payload, size_t size,
              uint32_t seq, int fd_to_send = -1);

    /**
     * @brief  接收一条消息
     * @param  out        [out] 解码结果
     * @param  timeout_ms <0 阻塞,0 立即返回,>0 等待毫秒
     * @return 1 收到消息;0 超时/无数据;-1 错误或对端关闭
     */
    int recv(Message &out, int timeout_ms = -1);

private:
    int m_fd = -1;
};

} /* namespace ipc */
} /* namespace ldesk */

#endif /* LDESK_IPC_CHANNEL_H */
