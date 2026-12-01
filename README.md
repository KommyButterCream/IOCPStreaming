# IOCPStreaming

IOCPNetwork DLL 기반으로 파일의 프레임 데이터를 여러 클라이언트에 공유 송신하고 재조립하는 C++20 콘솔 서버·클라이언트 예제입니다.

이 프로젝트는 실제 스트리밍 앱에 적용할 네트워크 전송 구조를 검증하는 범위로 구현했습니다. 화면 캡처, NVCodec 인코딩·디코딩, 영상 표시 기능은 포함하지 않습니다.

## 구현 범위

- 전용 영상 형식 파일의 헤더·코덱 설정·프레임 레코드 읽기와 검증
- `StreamInfo` → `StreamReady`를 통한 영상 수신 준비 확인
- 프레임을 청크 Packet으로 한 번 작성한 뒤 연결별 공유 참조로 브로드캐스트
- 클라이언트의 청크 순서·epoch·메타데이터 검사와 프레임 재조립
- 중간 접속 클라이언트는 다음 IDR 프레임부터 수신
- 연결·접속 실패·종료 상태 및 완성 프레임 통계 조회
- 송신 실패 연결 제외, 엔진 종료 대기 및 미완성 프레임 정리

현재 서버는 `next` 명령 한 번에 프레임 하나를 처리합니다. 송신 접수 성공은 상대의 수신 완료를 뜻하지 않습니다. 청크 송신 접수가 실패한 연결은 종료하며, 패킷 목록 생성 실패 시 콘솔은 서버를 중단합니다.

## 빌드 환경

- Windows x64
- Visual Studio 2026, C++ 데스크톱 개발 도구 및 Windows SDK
- MSVC v145, C++20
- IOCPNetwork의 동일 구성(Debug 또는 Release) x64 빌드 결과

현재 콘솔 예제와 합성 샘플 실행에는 NVIDIA GPU, CUDA, NVCodec이 필요하지 않습니다.

## 폴더 구조

```text
IOCPStreaming/
├─ IOCPStreaming.slnx
├─ Common/
│  ├─ FrameTypes.h / .cpp
│  ├─ StreamingProtocol.h / .cpp
│  └─ FrameAssembler.h / .cpp
├─ Support/
│  ├─ VideoFileFormat.h
│  └─ VideoFileReader.h / .cpp
├─ IOCPStreamingServer/
│  ├─ IOCPStreamingServer.vcxproj
│  ├─ IOCPStreamingServer.h / .cpp
│  └─ main.cpp
├─ IOCPStreamingClient/
│  ├─ IOCPStreamingClient.vcxproj
│  ├─ IOCPStreamingClient.h / .cpp
│  └─ main.cpp
└─ sample/
   ├─ qhd_transport_test.iocpvid
   └─ qhd_transport_test.json
```

`Common`은 영상·프로토콜 자료형과 재조립, `Support`는 파일 입력을 담당합니다. 서버·클라이언트 서비스 클래스는 엔진을 상속하지 않고 멤버로 보유하며 이벤트·패킷 핸들러를 등록합니다.

로컬 검증용 `Tests/`는 Git에서 제외되어 있으므로 저장소에 포함되지 않습니다.

## 저장소 배치 및 의존성

엔진은 별도 저장소이며 다음 상대 경로를 기준으로 참조합니다.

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

x64 프로젝트에는 다음 설정이 적용되어 있습니다.

- 헤더: `Module/IOCPNetwork/IOCPNetwork` 참조
- LIB: 엔진의 동일 구성 출력 폴더에 있는 `IOCPNetwork.lib` 링크
- DLL·PDB: 빌드 후 각 실행 파일 폴더로 복사
- 출력: `Build/x64/<Configuration>/<ProjectName>/`
- 중간 파일: `Build/Intermediate/<ProjectName>/x64/<Configuration>/`

서버와 클라이언트의 출력 폴더를 분리하여 서로 다른 실행 파일·DLL 복사 경로를 사용합니다. LIB는 링크 시 원래 엔진 출력 경로에서 참조하며 실행 폴더에 복사하지 않습니다. 소비 프로젝트에는 `IOCPNETWORK_EXPORTS`를 정의하지 않습니다.

## 빌드

1. IOCPNetwork를 원하는 구성의 x64로 먼저 빌드합니다.
2. `IOCPStreaming.slnx`를 Visual Studio에서 엽니다.
3. 엔진과 동일한 Debug 또는 Release 구성과 x64 플랫폼을 선택합니다.
4. 솔루션을 빌드합니다.

엔진을 변경했다면 엔진과 예제를 순서대로 다시 빌드합니다. 현재 빌드 대상의 EXE 또는 DLL을 사용 중인 프로세스는 빌드 전에 종료하세요.

## 실행

기본 통신 주소는 `127.0.0.1:9000`이며 동일 PC에서 실행합니다.

1. 서버 프로젝트의 **속성 → 디버깅 → 명령 인수**에 다음을 설정합니다.

   ```text
   "$(ProjectDir)..\sample\qhd_transport_test.iocpvid"
   ```

2. 서버를 실행합니다.
3. 클라이언트를 실행합니다. 클라이언트에는 명령 인수가 필요하지 않습니다.
4. 클라이언트에서 `status`를 입력하여 `Receiving` 상태를 확인합니다.
5. 서버에서 `next`를 입력하고 클라이언트에서 `status`로 수신 통계를 확인합니다.
6. 각 콘솔에서 `quit`을 입력하여 종료합니다.

| 프로그램 | 명령 | 동작 |
|---|---|---|
| 서버 | `next` | 파일에서 프레임 하나를 읽어 준비된 연결에 송신 접수 |
| 서버 | `quit` | 연결과 엔진 종료를 기다린 뒤 프로그램 종료 |
| 클라이언트 | `status` | 연결 상태·완성 프레임 수·영상 바이트 수 조회 |
| 클라이언트 | `quit` | 엔진 종료와 조립 중인 프레임 정리 후 프로그램 종료 |

준비된 연결이 없으면 서버는 파일을 읽지 않습니다. IDR 대기 연결만 있을 때 일반 프레임은 다음 IDR을 찾기 위해 건너뜁니다. 서버의 EOF는 자동 종료나 되감기가 아니며 `quit`을 기다립니다. 클라이언트도 접속 실패·상대 종료 후 상태를 조회할 수 있도록 콘솔을 유지합니다.

## 샘플과 검증 범위

[sample/qhd_transport_test.iocpvid](sample/qhd_transport_test.iocpvid)는 **2560×1440 메타데이터를 가진 합성 네트워크 검증 파일**입니다. 실제 디코딩 가능한 H.264 영상이 아니며, 일반 MP4/H.264 파일을 이 파일 대신 바로 입력할 수 없습니다.

- 전용 파일 헤더 48바이트 + 코덱 설정 + 프레임별 56바이트 레코드·데이터
- 프레임 6개, 영상 데이터 합계 350,950바이트
- 여러 청크로 분할되는 프레임과 단일 청크 프레임 포함
- 프레임 ID 0과 3을 IDR로 표시하여 중간 접속 검증
- 프레임별 크기·SHA-256은 [sample/qhd_transport_test.json](sample/qhd_transport_test.json)에 기록

클라이언트가 처음부터 모두 받았다면 `frames=6, frameBytes=350950`입니다. `frameBytes`에는 네트워크·청크 헤더가 포함되지 않습니다. 전송과 Job 처리는 비동기이므로 송신 직후 조회한 통계는 아직 증가하지 않았을 수 있습니다.

Debug·Release에서 다음을 검증했습니다.

- 파일·프로토콜·프레임 조립 단위 검증
- 공유 Packet의 저장소 주소 일치, 실패 시 참조 유지, 풀 고갈 후 저장소 재사용
- 실제 서버·클라이언트 다중 연결, 중간 IDR 참여, 프레임 수·크기 확인
- TCP 테스트 클라이언트를 통한 원본 프레임 바이트 일치 확인
- 잘못된 영상 정보·청크·epoch·순서 및 미완성 프레임 종료 처리
- 접속 거절, 중복 시작·종료, 즉시 종료, 같은 객체 재시작, Stop 없이 소멸

현재 제품 클라이언트는 조립 완료 후 통계를 갱신하고 프레임을 해제합니다. SHA-256 비교나 디코딩은 수행하지 않습니다. 파일 Reader 역시 예상 해시를 읽어 반환할 뿐 직접 계산·비교하지 않습니다.

## 실제 스트리밍 앱에서의 재사용

- `StreamingProtocol`: 영상 정보·청크 규격과 직렬화
- `FrameAssembler`: 수신 프레임 검증·재조립
- 서버의 청크 Packet 생성·공유 브로드캐스트 흐름
- 클라이언트의 영상 정보 설정·Ready 응답·완성 프레임 처리 흐름

`VideoFileReader`와 콘솔 입력 루프는 테스트 도구로 남기고, 실제 앱에서는 **인코더 출력 → 공유 송신**, **재조립 완료 → 디코더 입력**으로 연결합니다.

실제 QHD 영상 인코딩·디코딩, 프레임 해시 비교, 송신 속도·느린 수신자 정책, 부하·장시간 검증은 실제 앱에서 이어서 진행할 범위입니다. 현재 결과는 합성 데이터 기반 통신 구조 검증이며 실제 영상 품질이나 지속 전송 성능을 보장하지 않습니다.
