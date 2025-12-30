#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/applications-module.h"
#include "ns3/config-store-module.h"
#include "ns3/tcp-header.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("CubicCwndTraceExample");

// 這是您要的 Cwnd 變化追蹤函數 (Trace Sink)
// "cwad" (Congestion Window Adaptation Data) 的結果將由此函數輸出
static void CwndChange (Ptr<OutputStreamWrapper> stream, uint32_t oldCwnd, uint32_t newCwnd)
{
  // 輸出當前模擬時間 (秒) 和新的擁塞窗口大小 (段/MSS)
  *stream->GetStream () << Simulator::Now ().GetSeconds () << "\t" << newCwnd << std::endl;
}

// 追蹤並連接 TCP Socket 的 Cwnd 變化事件
static void TraceCwnd (Ptr<Socket> socket, Ptr<OutputStreamWrapper> stream)
{
  // 連接 "CongestionWindow" 追蹤源到 CwndChange 函數
  socket->TraceConnectWithoutContext ("CongestionWindow", MakeBoundCallback (&CwndChange, stream));
}

int main (int argc, char *argv[])
{
  // 1. 設定 CUBIC 作為預設的 TCP 擁塞控制演算法
  Config::SetDefault ("ns3::TcpL4Protocol::SocketType", StringValue ("ns3::TcpCubic"));
  // 預設的初始窗口大小 (通常為 10 MSS)
  //Config::SetDefault ("ns3::TcpSocketBase::InitialCwnd", UintegerValue (10)); 
  // 這是 ns-3 中設置特定 TCP 擁塞控制算法初始 Cwnd 的標準方法
 // Config::SetDefault ("ns3::TcpCubic::InitialCwnd", UintegerValue (10));
  // 2. 設定模擬時間
  double simulationTime = 20.0; // 模擬運行 20 秒

  // 3. 建立節點 (Server 和 Client)
  NodeContainer nodes;
  nodes.Create (2);

  // 4. 設定點對點鏈路屬性 (瓶頸鏈路)
  PointToPointHelper pointToPoint;
  pointToPoint.SetDeviceAttribute ("DataRate", StringValue ("10Mbps")); // 帶寬
  pointToPoint.SetChannelAttribute ("Delay", StringValue ("10ms"));     // 延遲 (RTT = 20ms)

  NetDeviceContainer devices;
  devices = pointToPoint.Install (nodes);

  // 5. 安裝網路堆疊 (Internet Stack)
  InternetStackHelper stack;
  stack.Install (nodes);

  // 6. 分配 IP 位址
  Ipv4AddressHelper address;
  address.SetBase ("10.1.1.0", "255.255.255.0");
  Ipv4InterfaceContainer interfaces = address.Assign (devices);

  // 7. 設置應用程式 (BulkSend/Server -> PacketSink/Client)
  
  // Client (接收端)
  uint16_t sinkPort = 8080;
  Address sinkAddress (InetSocketAddress (interfaces.GetAddress (1), sinkPort)); // 節點 1
  PacketSinkHelper packetSinkHelper ("ns3::TcpSocketFactory", sinkAddress);
  ApplicationContainer sinkApp = packetSinkHelper.Install (nodes.Get (1)); // 安裝在 Client 節點
  sinkApp.Start (Seconds (0.0));
  sinkApp.Stop (Seconds (simulationTime));

  // Server (傳輸端)
  BulkSendHelper bulkSendHelper ("ns3::TcpSocketFactory", sinkAddress);
  // 設定 BulkSend 應用程式以持續傳輸大量數據
  bulkSendHelper.SetAttribute ("MaxBytes", UintegerValue (0)); // 0 表示持續發送直到應用程式停止
  ApplicationContainer sourceApp = bulkSendHelper.Install (nodes.Get (0)); // 安裝在 Server 節點
  sourceApp.Start (Seconds (1.0)); // 1.0 秒開始傳輸
  sourceApp.Stop (Seconds (simulationTime));

// 8. 獲取 BulkSend 應用的實際 TCP Socket 並連接 Cwnd 追蹤
  
  // 設置輸出檔案
  AsciiTraceHelper ascii;
  Ptr<OutputStreamWrapper> stream = ascii.CreateFileStream ("cubic_cwnd_trace.dat");

  // 宣告一個 lambda 函數，用於在模擬運行中獲取並連接 Socket
  auto connectTrace = [&sourceApp, stream]() {
      // 獲取 BulkSend Application 的實例 (它是 sourceApp 容器中的第 0 個應用程式)
      Ptr<Application> app = sourceApp.Get (0); 
      
      // 使用 DynamicCast 轉換為 BulkSendApplication 類型
      Ptr<BulkSendApplication> bulkSendApp = DynamicCast<BulkSendApplication> (app);
      
      if (bulkSendApp)
      {
          // 從 BulkSendApplication 實例中獲取實際使用的 Socket
          Ptr<Socket> tcpSocket = bulkSendApp->GetSocket (); 
          if (tcpSocket)
          {
              TraceCwnd (tcpSocket, stream);
              NS_LOG_UNCOND ("Cwnd Trace Connected Successfully."); // 添加日誌確認
          }
      }
  };

  // 在 BulkSend Application 啟動之後（1.000000001 秒）調度執行連接追蹤
  // 必須在應用程式啟動後才能獲取到內部創建的 Socket
  Simulator::Schedule (Seconds (1.000000001), connectTrace);  // 9. 運行模擬
  Simulator::Stop (Seconds (simulationTime));
  Simulator::Run ();
  Simulator::Destroy ();
  
  return 0;
}
