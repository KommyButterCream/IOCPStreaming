#include "IOCPStreamingServer.h"

#include <exception>  // for std::exception
#include <filesystem> // for std::filesystem::path
#include <iostream>   // for std::wcout, std::wcerr, std::wcin, std::cerr, std::flush
#include <string>     // for std::wstring, std::getline

namespace
{
    int RunServer(const std::filesystem::path& videoPath)
    {
        IOCPStreaming::IOCPStreamingServer server;
        const IOCPStreaming::FrameLimits limits;

        const auto openResult = server.OpenVideo(videoPath, 1, limits);

        if (openResult != IOCPStreaming::VideoFileStatus::Success)
        {
            std::wcerr
                << L"OpenVideo failed. status="
                << static_cast<int>(openResult)
                << L'\n';

            return 1;
        }

        IOCPNetwork::ServerOptions options;

        options.bindAddress = "127.0.0.1";
        options.port = 9000;
        options.maxConnections = 8;

        // 큰 IDR 프레임도 여러 청크로 접수할 수 있도록 설정한다.
        options.network.maxPacketPoolBytes = 128 * 1024 * 1024;
        options.network.maxPendingSendPackets = 512;
        options.network.maxPendingSendBytes = 16 * 1024 * 1024;

        const auto startResult = server.Start(options);

        if (!startResult)
        {
            std::wcerr
                << L"Start failed. error="
                << static_cast<int>(startResult.error)
                << L", nativeError="
                << startResult.nativeError
                << L'\n';

            return 1;
        }

        std::wcout
            << L"Streaming server: 127.0.0.1:9000\n"
            << L"Video: " << videoPath.wstring() << L'\n'
            << L"Commands: next, quit\n";

        int exitCode = 0;
        std::wstring command;

        while (true)
        {
            std::wcout << L"> " << std::flush;

            if (!std::getline(std::wcin, command))
            {
                break;
            }

            if (command == L"quit")
            {
                break;
            }

            if (command != L"next")
            {
                std::wcout << L"Commands: next, quit\n";

                continue;
            }

            const auto result = server.BroadcastNextFrame();

            switch (result.status)
            {
            case IOCPStreaming::FrameBroadcastStatus::NotRunning:
                std::wcout << L"Server is not running.\n";
                break;

            case IOCPStreaming::FrameBroadcastStatus::NoReadyClients:
                std::wcout
                    << L"No ready clients. File position unchanged.\n";
                break;

            case IOCPStreaming::FrameBroadcastStatus::FrameProcessed:
                std::wcout
                    << L"Frame processed. queuedClients="
                    << result.queuedClients
                    << L", failedClients="
                    << result.failedClients
                    << L'\n';
                break;

            case IOCPStreaming::FrameBroadcastStatus::EndOfFile:
                std::wcout
                    << L"End of file. Enter quit to stop the server.\n";
                break;

            case IOCPStreaming::FrameBroadcastStatus::PacketBuildFailed:
                std::wcerr
                    << L"Frame packet creation failed. Stopping server.\n";

                exitCode = 1;
                break;

            case IOCPStreaming::FrameBroadcastStatus::ReadFailed:
                std::wcerr
                    << L"Video read failed. status="
                    << static_cast<int>(result.fileStatus)
                    << L'\n';

                exitCode = 1;
                break;
            }

            if (exitCode != 0)
            {
                break;
            }
        }

        std::wcout << L"Stopping server...\n";

        const auto stopResult = server.Stop();

        if (stopResult == IOCPNetwork::StopResult::InvalidCallContext)
        {
            std::wcerr << L"Stop rejected: invalid call context.\n";

            return 1;
        }

        std::wcout << L"Server stopped.\n";

        return exitCode;
    }
}

int wmain(int argc, wchar_t* argv[])
{
    if (argc != 2)
    {
        std::wcerr
            << L"Usage: IOCPStreamingServer.exe <video-file>\n";

        return 1;
    }

    try
    {
        return RunServer(std::filesystem::path(argv[1]));
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Server error: " << exception.what() << '\n';

        return 1;
    }
}