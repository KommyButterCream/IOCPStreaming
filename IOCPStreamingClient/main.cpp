#include "IOCPStreamingClient.h"

#include <exception> // for std::exception
#include <iostream>  // for std::cout, std::cerr, std::cin, std::flush
#include <string>    // for std::string, std::getline

namespace
{
    const char* GetStateName(IOCPStreaming::StreamingClientState state) noexcept
    {
        switch (state)
        {
        case IOCPStreaming::StreamingClientState::Stopped:
            return "Stopped";

        case IOCPStreaming::StreamingClientState::Connecting:
            return "Connecting";

        case IOCPStreaming::StreamingClientState::AwaitingStreamInfo:
            return "AwaitingStreamInfo";

        case IOCPStreaming::StreamingClientState::Receiving:
            return "Receiving";

        case IOCPStreaming::StreamingClientState::Disconnected:
            return "Disconnected";

        case IOCPStreaming::StreamingClientState::ConnectFailed:
            return "ConnectFailed";
        }

        return "Unknown";
    }

    void PrintSnapshot(const IOCPStreaming::StreamingClientSnapshot& snapshot)
    {
        std::cout
            << "State: " << GetStateName(snapshot.state)
            << ", frames=" << snapshot.completedFrames
            << ", frameBytes=" << snapshot.receivedFrameBytes
            << '\n';

        if (snapshot.state == IOCPStreaming::StreamingClientState::Disconnected ||
            snapshot.state == IOCPStreaming::StreamingClientState::ConnectFailed)
        {
            std::cout
                << "Disconnect reason="
                << static_cast<int>(snapshot.disconnectInfo.reason)
                << ", nativeError="
                << snapshot.disconnectInfo.nativeError
                << ", shutdownTimedOut="
                << snapshot.disconnectInfo.shutdownTimedOut
                << '\n';
        }
    }

    int RunClient()
    {
        IOCPStreaming::IOCPStreamingClient client;

        IOCPNetwork::ClientOptions options;
        options.serverAddress = "127.0.0.1";
        options.port = 9000;

        const IOCPStreaming::FrameLimits limits;

        const auto startResult = client.Start(options, limits);

        if (!startResult)
        {
            std::cerr
                << "Start failed. error="
                << static_cast<int>(startResult.error)
                << ", nativeError="
                << startResult.nativeError
                << '\n';

            return 1;
        }

        std::cout
            << "Connection requested: 127.0.0.1:9000\n"
            << "Commands: status, quit\n";

        std::string command;

        while (true)
        {
            std::cout << "> " << std::flush;

            if (!std::getline(std::cin, command))
            {
                break;
            }

            if (command == "quit")
            {
                break;
            }

            if (command == "status")
            {
                PrintSnapshot(client.GetSnapshot());

                continue;
            }

            std::cout << "Commands: status, quit\n";
        }

        // Stop이 상태를 Stopped로 바꾸기 전에 종료 사유를 출력한다.
        PrintSnapshot(client.GetSnapshot());

        std::cout << "Stopping client...\n";

        const auto stopResult = client.Stop();

        if (stopResult == IOCPNetwork::StopResult::InvalidCallContext)
        {
            std::cerr << "Stop rejected: invalid call context.\n";

            return 1;
        }

        PrintSnapshot(client.GetSnapshot());

        std::cout << "Client stopped.\n";

        return 0;
    }
}

int main()
{
    try
    {
        return RunClient();
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Client error: " << exception.what() << '\n';

        return 1;
    }
}