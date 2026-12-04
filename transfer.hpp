#ifndef TRANSFER_HPP
#define TRANSFER_HPP

namespace transfer {
  constexpr unsigned short defaultPort = 50000;

  unsigned short parsePort(const wchar_t *text);
}

#endif
