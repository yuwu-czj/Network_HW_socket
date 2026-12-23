#include <arpa/inet.h>      // 提供 inet_addr() 等 IP 位址轉換函式
#include <netinet/in.h>     // 提供 sockaddr_in 結構與 htons() 等位元組序轉換
#include <stdio.h>          // 提供 printf() 標準輸出函式
#include <string.h>         // 提供 bzero()／字串相關宣告（部分系統需搭配 strings.h）
#include <sys/socket.h>     // 提供 socket(), connect(), send(), recv() 與常數定義
#include <unistd.h>         // 提供 close() 關閉檔案描述子（socket）

int main(int argc, char *argv[]) { // 程式進入點；argc 為參數數量，argv 為參數陣列
    (void)argc;             // 明確標記未使用 argc，避免編譯器發出 unused parameter 警告
    (void)argv;             // 明確標記未使用 argv，避免編譯器發出 unused parameter 警告

    // socket 的建立
    int sockfd = 0;         // 宣告 socket 檔案描述子（fd），初始值設為 0
    sockfd = socket(AF_INET, SOCK_STREAM, 0); // 建立 IPv4 (AF_INET) 的 TCP (SOCK_STREAM) socket
    if (sockfd == -1) {     // 若建立失敗（回傳 -1）
        printf("Fail to create a socket."); // 印出錯誤訊息
        return 1;           // 以非 0 狀態碼結束程式
    }

    // socket 的連線
    struct sockaddr_in info; // 宣告 IPv4 socket 位址結構
    bzero(&info, sizeof(info)); // 將 info 記憶體區塊清零，避免殘留垃圾值
    info.sin_family = PF_INET; // 設定協定族（實務上與 AF_INET 等價）

    // localhost test
    info.sin_addr.s_addr = inet_addr("127.0.0.1"); // 將本機 loopback 字串轉成網路位元組序 IP
    info.sin_port = htons(8700); // 將埠號 8700 轉成網路位元組序（Big-Endian）

    int err = connect(sockfd, (struct sockaddr *)&info, sizeof(info)); // 向伺服器發起 TCP 連線
    if (err == -1) {        // 若連線失敗（例如 Server 沒開或 port 被擋）
        printf("Connection error"); // 印出連線錯誤訊息
        close(sockfd);      // 關閉已建立的 socket，避免洩漏 fd
        return 1;           // 以錯誤碼結束程式
    }

    // Send a message to server
    char message[] = {"Hi there"}; // 要送出的字串（含結尾 '\0'，共 9 bytes）
    char receiveMessage[100] = {}; // 接收伺服器回覆的緩衝區，並全部初始化為 0
    send(sockfd, message, sizeof(message), 0); // 將 message 送往伺服器（旗標 0 為預設阻塞傳送）
    recv(sockfd, receiveMessage, sizeof(receiveMessage), 0); // 從伺服器接收資料寫入 receiveMessage
    printf("%s", receiveMessage); // 印出收到的伺服器訊息
    printf("close Socket\n"); // 印出準備關閉 socket 的提示
    close(sockfd);          // 關閉 TCP 連線並釋放 socket 資源
    return 0;               // 正常結束程式
}

