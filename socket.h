#ifndef __SOCKET__H_
#define __SOCKET__H_
//头文件区//
#include <winsock2.h>
#include <stdio.h>
#pragma comment(lib, "ws2_32.lib")
//define区//
#define PORT 5201

//初始化 winsock
int WsockInit(WSADATA *wsaData);
//创建监听 socket
SOCKET CreateListenSocket(unsigned short port);
//阻塞等待新客户端接入（返回 0 表示监听失败）
int AcceptClient(SOCKET server);
//阻塞按行读取指令（以 '\r' 或 '\n' 结束）
//返回 1 表示取到一条完整指令，写入 line；返回 0 表示客户端断开/出错（已关闭连接）
int RecvLine(char *line, int lineSize);
//当前是否有客户端在线（1 在线，0 不在线）
int ClientConnected(void);
//给当前客户端发送一条应答（自动补 '\n'）
int SendClient(const char *msg);
//关闭客户端连接与监听 socket
void CloseClient(void);
void CloseServer(SOCKET server);

#endif
