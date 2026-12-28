#ifndef NHUB_PORT_PROBE_H
#define NHUB_PORT_PROBE_H

#include <stdbool.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

/* Non-blocking 127.0.0.1 TCP probe with 40 ms timeout (C11 & C++17 safe). */
static inline bool nhub_probe_localhost_port(unsigned short port) {
  if (port == 0U) {
    return false;
  }
#ifdef _WIN32
  static bool wsa_ready = false;
  if (!wsa_ready) {
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
      return false;
    }
    wsa_ready = true;
  }
  SOCKET fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (fd == INVALID_SOCKET) {
    return false;
  }
  u_long nonblock = 1;
  ioctlsocket(fd, (long)FIONBIO, &nonblock);
#else
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return false;
  }
  int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0) {
    close(fd);
    return false;
  }
#endif

  struct sockaddr_in addr;
  memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

  bool ok = false;
#ifdef _WIN32
  int rc = connect(fd, (struct sockaddr *)&addr, (int)sizeof(addr));
  if (rc == 0) {
    ok = true;
  } else if (WSAGetLastError() == WSAEWOULDBLOCK) {
    fd_set wfds;
    FD_ZERO(&wfds);
    FD_SET(fd, &wfds);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 40000;
    if (select(0, NULL, &wfds, NULL, &tv) > 0 && FD_ISSET(fd, &wfds)) {
      int so_err = -1;
      int slen = (int)sizeof(so_err);
      if (getsockopt(fd, SOL_SOCKET, SO_ERROR, (char *)&so_err, &slen) == 0 && so_err == 0) {
        ok = true;
      }
    }
  }
  closesocket(fd);
#else
  int rc = connect(fd, (struct sockaddr *)&addr, sizeof(addr));
  if (rc == 0) {
    ok = true;
  } else if (errno == EINPROGRESS) {
    fd_set wfds;
    FD_ZERO(&wfds);
    FD_SET(fd, &wfds);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 40000;
    if (select(fd + 1, NULL, &wfds, NULL, &tv) > 0 && FD_ISSET(fd, &wfds)) {
      int so_err = -1;
      socklen_t slen = (socklen_t)sizeof(so_err);
      if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_err, &slen) == 0 && so_err == 0) {
        ok = true;
      }
    }
  }
  close(fd);
#endif
  return ok;
}

#endif /* NHUB_PORT_PROBE_H */
