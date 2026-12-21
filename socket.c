#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <stdio.h>
#include <string.h>
#include "socket.h"

// 单客户端模型（与界面一一对应）
static SOCKET g_client = INVALID_SOCKET;
static char g_recvbuf[1024];
static int g_recvlen = 0;

// 从接收缓冲区里取出一行（以 '\r' 或 '\n' 结束），自动跳过空行
static int ExtractLine(char *line, int lineSize)
{
    while (1) {
        int pos = -1;
        for (int i = 0; i < g_recvlen; ++i) {
            if (g_recvbuf[i] == '\n' || g_recvbuf[i] == '\r') {
                pos = i;
                break;
            }
        }
        if (pos < 0)
            return 0;

        int n = (pos < lineSize - 1) ? pos : lineSize - 1;
        memcpy(line, g_recvbuf, (size_t)n);
        line[n] = '\0';

        // 消费这一行以及后面的连续换行符
        int consume = pos + 1;
        while (consume < g_recvlen &&(g_recvbuf[consume] == '\n' || g_recvbuf[consume] == '\r')) {
            consume++;
        }
        g_recvlen -= consume;
        memmove(g_recvbuf, g_recvbuf + consume, (size_t)g_recvlen);

        if (n > 0)
            return 1;
        // 空行：继续取下一行
    }
}

// 初始化winsock
int WsockInit(WSADATA *wsaData)
{
    int ret = WSAStartup(MAKEWORD(2, 2), wsaData);
    if (ret != 0)
    {
        printf("WSAStartup failed, err: %d\n", WSAGetLastError());
        return -1;
    }
    return 0;
}
// 创建并绑定监听socket
SOCKET CreateListenSocket(unsigned short port)
{
    SOCKET server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (server == INVALID_SOCKET)
    {
        printf("socket failed, err: %d\n", WSAGetLastError());
        return INVALID_SOCKET;
    }
    // 允许端口快速复用，避免重启时 bind 失败
    BOOL reuse = TRUE;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) == SOCKET_ERROR)
    {
        printf("bind failed, err: %d\n", WSAGetLastError());
        closesocket(server);
        return INVALID_SOCKET;
    }
    if (listen(server, 3) == SOCKET_ERROR)
    {
        printf("listen failed, err: %d\n", WSAGetLastError());
        closesocket(server);
        return INVALID_SOCKET;
    }
    printf("server is listening %d...\n", port);
    return server;
}

void CloseClient(void)
{
    if (g_client != INVALID_SOCKET)
    {
        closesocket(g_client);
        g_client = INVALID_SOCKET;
    }
    g_recvlen = 0;
}

void CloseServer(SOCKET server)
{
    CloseClient();
    if (server != INVALID_SOCKET)
        closesocket(server);
}

int AcceptClient(SOCKET server)
{
    SOCKET c = accept(server, NULL, NULL);
    if (c == INVALID_SOCKET)
    {
        printf("accept fail, err: %d\n", WSAGetLastError());
        return 0;
    }
    g_client = c;
    g_recvlen = 0;
    printf("client connected\n");
    return 1;
}

int RecvLine(char *line, int lineSize)
{
    if (line == NULL || lineSize <= 0)
        return 0;

    //缓冲区里已有完整行则直接返回
    if (ExtractLine(line, lineSize))
        return 1;

    if (g_client == INVALID_SOCKET)
        return 0;

    //阻塞读取，直到取到一行或连接断开
    while (1)
    {
        char tmp[256];
        int n = recv(g_client, tmp, sizeof(tmp), 0);
        if (n > 0)
        {
            if (g_recvlen + n >= (int)sizeof(g_recvbuf))
            {
                // 超长无换行数据：丢弃并断开异常连接
                printf("recv buffer overflow, close client\n");
                CloseClient();
                return 0;
            }
            memcpy(g_recvbuf + g_recvlen, tmp, (size_t)n);
            g_recvlen += n;
            if (ExtractLine(line, lineSize))
                return 1;
        }
        else if (n == 0)
        {
            printf("client closed\n");
            CloseClient();
            return 0;
        }
        else
        {
            printf("recv fail, err: %d\n", WSAGetLastError());
            CloseClient();
            return 0;
        }
    }
}

int ClientConnected(void)
{
    return g_client != INVALID_SOCKET;
}

int SendClient(const char *msg)
{
    if (g_client == INVALID_SOCKET || msg == NULL)
        return -1;

    int len = (int)strlen(msg);
    int sent = 0;
    while (sent < len)
    {
        int n = send(g_client, msg + sent, len - sent, 0);
        if (n <= 0)
            return -1;
        sent += n;
    }
    if (send(g_client, "\n", 1, 0) <= 0)
        return -1;
    return 0;
}
