#include "transfer.hpp"

#include <algorithm>
#include <array>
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
#include <mswsock.h>

namespace transfer {
  namespace detail {
    constexpr char saved = 'K';
    constexpr unsigned int wordBits = 32;
    constexpr DWORD chunkLimit = 1UL << 30;
    constexpr DWORD socketTimeout = 30000;
    using FileSizeHeader = std::array< std::uint32_t, 2 >;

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

    static sockaddr_in makeAddress(unsigned short port)
    {
      sockaddr_in address{};
      address.sin_family = AF_INET;
      address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
      address.sin_port = htons(port);
      return address;
    }

    static void setTimeouts(SOCKET connection)
    {
      const auto value = reinterpret_cast< const char * >(&socketTimeout);
      const int length = sizeof(socketTimeout);
      if (setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, value, length) == SOCKET_ERROR) {
        throwSocketError("setsockopt(SO_RCVTIMEO)");
      }
      if (setsockopt(connection, SOL_SOCKET, SO_SNDTIMEO, value, length) == SOCKET_ERROR) {
        throwSocketError("setsockopt(SO_SNDTIMEO)");
      }
    }

    static void sendAll(SOCKET connection, const char *data, int size)
    {
      while (size > 0) {
        const int sent = send(connection, data, size, 0);
        if (sent == SOCKET_ERROR) {
          throwSocketError("send");
        }
        if (sent == 0) {
          throw std::runtime_error("Connection stopped accepting data");
        }
        data += sent;
        size -= sent;
      }
    }

    static int receiveSome(SOCKET connection, char *data, int size)
    {
      const int received = recv(connection, data, size, 0);
      if (received == SOCKET_ERROR) {
        throwSocketError("recv");
      }
      return received;
    }

    static void receiveAll(SOCKET connection, char *data, int size)
    {
      while (size > 0) {
        const int received = receiveSome(connection, data, size);
        if (received == 0) {
          throw std::runtime_error("Connection closed before all expected data arrived");
        }
        data += received;
        size -= received;
      }
    }

    static void finishSending(SOCKET connection)
    {
      if (shutdown(connection, SD_SEND) == SOCKET_ERROR) {
        throwSocketError("shutdown");
      }
    }

    static LPFN_TRANSMITFILE loadTransmitFile(SOCKET connection)
    {
      GUID identifier = WSAID_TRANSMITFILE;
      LPFN_TRANSMITFILE transmitFile = nullptr;
      DWORD returned = 0;
      const int status = WSAIoctl(connection, SIO_GET_EXTENSION_FUNCTION_POINTER,
          &identifier, sizeof(identifier), &transmitFile, sizeof(transmitFile), &returned, nullptr, nullptr);
      if (status == SOCKET_ERROR) {
        throwSocketError("WSAIoctl(WSAID_TRANSMITFILE)");
      }
      if ((transmitFile == nullptr) || (returned != sizeof(transmitFile))) {
        throw std::runtime_error("TransmitFile extension is unavailable");
      }
      return transmitFile;
    }

    static void transmitPayload(SOCKET connection, HANDLE source, std::uint64_t size)
    {
      const auto transmitFile = loadTransmitFile(connection);
      std::uint64_t sent = 0;
      while (sent < size) {
        const auto count = static_cast< DWORD >(std::min< std::uint64_t >(chunkLimit, size - sent));
        LARGE_INTEGER offset{};
        offset.QuadPart = static_cast< LONGLONG >(sent);
        if (!SetFilePointerEx(source, offset, nullptr, FILE_BEGIN)) {
          throwFileError("SetFilePointerEx");
        }
        if (!transmitFile(connection, source, count, 0, nullptr, nullptr, 0)) {
          throwSocketError("TransmitFile");
        }
        sent += count;
      }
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

std::uint64_t transfer::sendFile(const wchar_t *path, unsigned short port)
{
  const detail::File source(CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
      OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
  if (GetFileType(source.get()) != FILE_TYPE_DISK) {
    throw std::runtime_error("Source must be a disk file");
  }
  LARGE_INTEGER length{};
  if (!GetFileSizeEx(source.get(), &length)) {
    detail::throwFileError("GetFileSizeEx");
  }
  const auto size = static_cast< std::uint64_t >(length.QuadPart);

  const detail::Winsock winsock;
  const detail::Socket connection(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
  const auto address = detail::makeAddress(port);
  const auto socketAddress = reinterpret_cast< const sockaddr * >(&address);
  if (connect(connection.get(), socketAddress, sizeof(address)) == SOCKET_ERROR) {
    detail::throwSocketError("connect");
  }
  detail::setTimeouts(connection.get());

  const detail::FileSizeHeader header{
    htonl(static_cast< std::uint32_t >(size >> detail::wordBits)),
    htonl(static_cast< std::uint32_t >(size))
  };
  const auto bytes = reinterpret_cast< const char * >(header.data());
  detail::sendAll(connection.get(), bytes, sizeof(header));
  detail::transmitPayload(connection.get(), source.get(), size);
  detail::finishSending(connection.get());

  char reply = 0;
  detail::receiveAll(connection.get(), &reply, sizeof(reply));
  if (reply != detail::saved) {
    throw std::runtime_error("Receiver did not confirm the saved file");
  }
  return size;
}
