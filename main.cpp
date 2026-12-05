#include <cwchar>
#include <iostream>
#include <stdexcept>
#include "transfer.hpp"

int wmain(int argc, wchar_t **argv)
{
  constexpr int requiredArguments = 3;
  constexpr int optionalArguments = 4;
  if ((argc != requiredArguments) && (argc != optionalArguments)) {
    std::cerr << "Usage: transfer.exe <send|receive> <file> [port]\n";
    return 1;
  }

  try {
    const bool sending = std::wcscmp(argv[1], L"send") == 0;
    const bool receiving = std::wcscmp(argv[1], L"receive") == 0;
    if (!sending && !receiving) {
      throw std::invalid_argument("Mode must be send or receive");
    }
    if (argv[2][0] == L'\0') {
      throw std::invalid_argument("File path must not be empty");
    }

    const unsigned short port = (argc == optionalArguments) ? transfer::parsePort(argv[3]) : transfer::defaultPort;
    if (sending) {
      const auto size = transfer::sendFile(argv[2], port);
      std::cout << "Sent " << size << " bytes. Receiver saved the file.\n";
    } else {
      const auto size = transfer::receiveFile(argv[2], port);
      std::cout << "Received " << size << " bytes. File saved.\n";
    }
    return 0;
  } catch (const std::invalid_argument &error) {
    std::cerr << error.what() << '\n';
    return 1;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 2;
  }
}
