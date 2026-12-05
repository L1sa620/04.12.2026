#ifndef TRANSFER_HPP
#define TRANSFER_HPP

#include <cstdint>

namespace transfer {
  constexpr unsigned short defaultPort = 50000;

  unsigned short parsePort(const wchar_t *text);
  std::uint64_t sendFile(const wchar_t *path, unsigned short port);
  std::uint64_t receiveFile(const wchar_t *path, unsigned short port);
}

#endif
