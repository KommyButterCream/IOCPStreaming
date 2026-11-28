# IOCPStreaming

IOCPNetwork DLL을 활용해 QHD 인코딩 영상 파일을 여러 TCP 클라이언트에 전송하고, 프레임 재조립과 데이터 무결성을 검증하기 위한 C++20 콘솔 서버·클라이언트 프로젝트입니다.

## 빌드 환경

- Windows x64
- Visual Studio 2026, C++ 데스크톱 개발 도구 및 Windows SDK
- MSVC v145, C++20
- IOCPNetwork의 동일 구성(Debug 또는 Release) x64 빌드 결과

인코딩된 파일의 전송·재조립 검증에는 CUDA와 NVCodec이 필요하지 않습니다. NVIDIA GPU와 관련 모듈은 영상 샘플 인코딩 또는 디코딩을 수행하는 도구에서 사용합니다.

## 폴더 구조

```text
IOCPStreaming/
├─ IOCPStreaming.slnx
├─ Common/
│  ├─ FrameTypes.h
│  ├─ StreamingProtocol.h
│  ├─ StreamingProtocol.cpp
│  ├─ FrameAssembler.h
│  └─ FrameAssembler.cpp
├─ IOCPStreamingServer/
│  ├─ IOCPStreamingServer.vcxproj
│  └─ main.cpp
└─ IOCPStreamingClient/
   ├─ IOCPStreamingClient.vcxproj
   └─ main.cpp
```

솔루션에 포함된 서버·클라이언트와 공통 코드 기준의 구조입니다. `Common`에는 영상 정보·프레임 자료형, 서비스 패킷 규격, 프레임 재조립 코드를 둡니다.

## 저장소 배치 및 의존성

엔진 소스와 바이너리는 별도 저장소에서 관리합니다. 엔진 참조는 다음 배치를 기준으로 구성합니다.

```text
Workspace/
├─ Applications/
│  └─ IOCPStreaming/
└─ Module/
   └─ IOCPNetwork/
      ├─ IOCPNetwork/
      │  ├─ IOCPServer.h
      │  └─ IOCPClient.h
      └─ x64/
         ├─ Debug/    # IOCPNetwork.lib, IOCPNetwork.dll, IOCPNetwork.pdb
         └─ Release/  # IOCPNetwork.lib, IOCPNetwork.dll, IOCPNetwork.pdb
```

- 헤더: `Module/IOCPNetwork/IOCPNetwork`를 포함 경로로 사용합니다.
- LIB: 엔진의 동일 구성 x64 출력 폴더에서 참조합니다.
- DLL: 실행 파일에서 로드할 수 있는 위치에 배치해야 합니다.
- PDB: 엔진 내부 디버깅 시 해당 DLL과 함께 생성된 파일을 사용합니다.
- 소비 프로젝트에는 `IOCPNETWORK_EXPORTS`를 정의하지 않습니다.

## 빌드

엔진 포함·라이브러리 경로, DLL·PDB 복사 및 출력·중간 디렉터리 설정은 별도로 구성해야 합니다. 아래는 해당 설정을 적용한 뒤의 빌드 순서입니다.

1. IOCPNetwork 솔루션을 원하는 구성의 x64로 먼저 빌드합니다.
2. `IOCPStreaming.slnx`를 Visual Studio에서 엽니다.
3. 엔진과 동일한 Debug 또는 Release 구성 및 x64 플랫폼을 선택합니다.
4. 솔루션을 빌드합니다.

엔진을 수정했다면 엔진을 먼저 다시 빌드하고, 실행 폴더의 DLL·PDB도 함께 갱신해야 합니다.
