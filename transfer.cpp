#include "transfer.hpp"

#include <stdexcept>
#include <system_error>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>

namespace transfer {
  namespace detail {
    class Winsock {
    public:
      Winsock();
      Winsock(const Winsock &) = delete;
      ~Winsock();
      Winsock &operator=(const Winsock &) = delete;
    };

    class Socket {
    public:
      Socket(const Socket &) = delete;
      explicit Socket(SOCKET value);
      ~Socket();
      Socket &operator=(const Socket &) = delete;
      SOCKET get() const;

    private:
      const SOCKET value_;
    };

    class File {
    public:
      File(const File &) = delete;
      explicit File(HANDLE value);
      ~File();
      File &operator=(const File &) = delete;
      HANDLE get() const;
      void close();

    private:
      HANDLE value_;
    };

    [[noreturn]] static void throwSocketError(const char *operation)
    {
      const int error = WSAGetLastError();
      throw std::system_error(error, std::system_category(), operation);
    }

    [[noreturn]] static void throwFileError(const char *operation)
    {
      const auto error = static_cast< int >(GetLastError());
      throw std::system_error(error, std::system_category(), operation);
    }

  }
}

transfer::detail::Winsock::Winsock()
{
  constexpr BYTE version = 2;
  WSADATA data{};
  const int error = WSAStartup(MAKEWORD(version, version), &data);
  if (error != 0) {
    throw std::system_error(error, std::system_category(), "WSAStartup");
  }
}

transfer::detail::Winsock::~Winsock()
{
  WSACleanup();
}

transfer::detail::Socket::Socket(SOCKET value):
  value_(value)
{
  if (value_ == INVALID_SOCKET) {
    throwSocketError("socket/accept");
  }
}

transfer::detail::Socket::~Socket()
{
  closesocket(value_);
}

SOCKET transfer::detail::Socket::get() const
{
  return value_;
}

transfer::detail::File::File(HANDLE value):
  value_(value)
{
  if (value_ == INVALID_HANDLE_VALUE) {
    throwFileError("CreateFileW");
  }
}

transfer::detail::File::~File()
{
  if (value_ != INVALID_HANDLE_VALUE) {
    CloseHandle(value_);
  }
}

HANDLE transfer::detail::File::get() const
{
  return value_;
}

void transfer::detail::File::close()
{
  if (!CloseHandle(value_)) {
    throwFileError("CloseHandle");
  }
  value_ = INVALID_HANDLE_VALUE;
}

unsigned short transfer::parsePort(const wchar_t *text)
{
  constexpr unsigned int radix = 10;
  constexpr unsigned int maximum = 65535;
  unsigned int port = 0;
  for (const wchar_t *current = text; *current != L'\0'; ++current) {
    if ((*current < L'0') || (*current > L'9')) {
      throw std::invalid_argument("Port must be an integer from 1 to 65535");
    }
    port = (port * radix) + static_cast< unsigned int >(*current - L'0');
    if (port > maximum) {
      throw std::invalid_argument("Port must be an integer from 1 to 65535");
    }
  }
  if (port == 0) {
    throw std::invalid_argument("Port must be an integer from 1 to 65535");
  }
  return static_cast< unsigned short >(port);
}
