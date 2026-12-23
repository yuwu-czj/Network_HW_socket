#include <arpa/inet.h>      // 提供 IP 位址轉換相關宣告
#include <netinet/in.h>     // 提供 sockaddr_in、INADDR_ANY、htons()
#include <stdio.h>          // 提供 printf()
#include <string.h>         // 提供 bzero()／記憶體與字串操作宣告
#include <sys/socket.h>     // 提供 socket(), bind(), listen(), accept(), send(), recv()
#include <unistd.h>         // 提供 close()（此份範例未呼叫，但屬 POSIX socket 標配）

int main(int argc, char *argv[]) { // 伺服器程式進入點
    (void)argc;             // 避免未使用 argc 警告
    (void)argv;             // 避免未使用 argv 警告

    // socket 的建立
    char inputBuffer[256] = {}; // 存放 Client 傳來資料的緩衝區，初始化為全 0
    char message[] = {"Hi,this is server.\n"}; // 連線建立後要回傳給 Client 的固定字串
    int sockfd = 0, forClientSockfd = 0; // sockfd 為監聽用 socket；forClientSockfd 為個別連線 socket

    sockfd = socket(AF_INET, SOCK_STREAM, 0); // 建立 IPv4 TCP 監聽 socket
    if (sockfd == -1) {     // 若建立失敗
        printf("Fail to create a socket."); // 印出錯誤提示
        return 1;           // 結束程式
    }

    // socket 的連線
    struct sockaddr_in serverInfo, clientInfo; // serverInfo 存本機綁定位址；clientInfo 存連入的客戶端資訊
    socklen_t addrlen = sizeof(clientInfo); // accept() 需要的結構長度變數
    bzero(&serverInfo, sizeof(serverInfo)); // 將 serverInfo 清零
    serverInfo.sin_family = PF_INET; // 設定 IPv4 位址族
    serverInfo.sin_addr.s_addr = INADDR_ANY; // 綁定所有本機網卡介面（0.0.0.0）
    serverInfo.sin_port = htons(8700); // 設定監聽埠號 8700（轉為網路位元組序）

    bind(sockfd, (struct sockaddr *)&serverInfo, sizeof(serverInfo)); // 將 socket 綁定到 0.0.0.0:8700
    listen(sockfd, 5);      // 開始監聽連線，backlog 設為 5（待完成交握排隊上限）

    while (1) {             // 無限迴圈：循序處理每一組連入的 Client
        forClientSockfd = accept(sockfd, (struct sockaddr *)&clientInfo, &addrlen); // 阻塞等待並接受一條連線
        send(forClientSockfd, message, sizeof(message), 0); // 立即傳送歡迎訊息給該 Client
        recv(forClientSockfd, inputBuffer, sizeof(inputBuffer), 0); // 接收該 Client 傳來的訊息
        printf("Get:%s\n", inputBuffer); // 印出收到的內容
    }

    return 0;               // 理論上不會走到（因上方為 while(1)）
}

