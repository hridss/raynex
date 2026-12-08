// S2Arm: translate handshake transport/authentication failures and always restore socket blocking mode.
using Ryujinx.HLE.HOS.Services.Sockets.Bsd;
using Ryujinx.HLE.HOS.Services.Sockets.Bsd.Impl;
using Ryujinx.HLE.HOS.Services.Sockets.Bsd.Proxy;
using Ryujinx.HLE.HOS.Services.Sockets.Sfdnsres.Proxy;
using Ryujinx.HLE.HOS.Services.Ssl.Types;
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Authentication;

namespace Ryujinx.HLE.HOS.Services.Ssl.SslService
{
    class SslManagedSocketConnection : ISslConnectionBase
    {
        public int SocketFd { get; }

        public ISocket Socket { get; }

        private readonly BsdContext _bsdContext;
        private readonly SslVersion _sslVersion;
        private SslStream _stream;
        private bool _isBlockingSocket;
        private int _previousReadTimeout;

        public SslManagedSocketConnection(BsdContext bsdContext, SslVersion sslVersion, int socketFd, ISocket socket)
        {
            _bsdContext = bsdContext;
            _sslVersion = sslVersion;

            SocketFd = socketFd;
            Socket = socket;
        }

        private void StartSslOperation()
        {
            // Save blocking state
            _isBlockingSocket = Socket.Blocking;

            // Force blocking for SslStream
            Socket.Blocking = true;
        }

        private void EndSslOperation()
        {
            // Restore blocking state
            Socket.Blocking = _isBlockingSocket;
        }

        private void StartSslReadOperation()
        {
            StartSslOperation();

            if (!_isBlockingSocket)
            {
                _previousReadTimeout = _stream.ReadTimeout;

                _stream.ReadTimeout = 1;
            }
        }

        private void EndSslReadOperation()
        {
            if (!_isBlockingSocket)
            {
                _stream.ReadTimeout = _previousReadTimeout;
            }

            EndSslOperation();
        }

        // NOTE: We silence warnings about TLS 1.0 and 1.1 as games will likely use it.
#pragma warning disable SYSLIB0039
        private SslProtocols TranslateSslVersion(SslVersion version)
        {
            return (version & SslVersion.VersionMask) switch
            {
                SslVersion.Auto => SslProtocols.Tls | SslProtocols.Tls11 | SslProtocols.Tls12 | SslProtocols.Tls13,
                SslVersion.TlsV10 => SslProtocols.Tls,
                SslVersion.TlsV11 => SslProtocols.Tls11,
                SslVersion.TlsV12 => SslProtocols.Tls12,
                SslVersion.TlsV13 => SslProtocols.Tls13,
                _ => throw new NotImplementedException(version.ToString()),
            };
        }
#pragma warning restore SYSLIB0039

        /// <summary>
        /// Retrieve the hostname of the current remote in case the provided hostname is null or empty.
        /// </summary>
        /// <param name="hostName">The current hostname</param>
        /// <returns>Either the resolved or provided hostname</returns>
        /// <remarks>
        /// This is done to avoid getting an <see cref="System.Security.Authentication.AuthenticationException"/>
        /// as the remote certificate will be rejected with <c>RemoteCertificateNameMismatch</c> due to an empty hostname.
        /// This is not what the switch does!
        /// It might just skip remote hostname verification if the hostname wasn't set with <see cref="ISslConnection.SetHostName"/> before.
        /// TODO: Remove this as soon as we know how the switch deals with empty hostnames
        /// </remarks>
        private string RetrieveHostName(string hostName)
        {
            if (!string.IsNullOrEmpty(hostName))
            {
                return hostName;
            }

            // [Nextendo] 游戏按 IP 开 TLS（没设主机名）时，把重定向到该 IP 的原始主机名补成 SNI：
            //   服务器按 SNI 分流，少了它连接会被丢（wiki integration#ig-network）。
            try
            {
                if (Socket.RemoteEndPoint is IPEndPoint endpoint &&
                    DnsMitmResolver.LastHostForIp.TryGetValue(endpoint.Address.ToString(), out string original) &&
                    !string.IsNullOrEmpty(original))
                {
                    return original;
                }
            }
            catch (Exception)
            {
                // 取不到远端地址就退回反向 DNS。
            }

            try
            {
                return Dns.GetHostEntry(Socket.RemoteEndPoint.Address).HostName;
            }
            catch (SocketException)
            {
                return hostName;
            }
        }

        // 解析游戏传下来的 ALPN 线格式（[len][name]…，即 SetNextAlpnProto 的格式）；只认 NPLN / NEX 会要的两种。
        private static List<SslApplicationProtocol> ParseAlpnWire(byte[] wire)
        {
            List<SslApplicationProtocol> list = new();

            if (wire == null)
            {
                return list;
            }

            int i = 0;

            while (i < wire.Length)
            {
                int length = wire[i++];

                if (length <= 0 || i + length > wire.Length)
                {
                    break;
                }

                string name = System.Text.Encoding.ASCII.GetString(wire, i, length);
                i += length;

                if (name == "h2")
                {
                    list.Add(SslApplicationProtocol.Http2);
                }
                else if (name == "http/1.1")
                {
                    list.Add(SslApplicationProtocol.Http11);
                }
            }

            return list;
        }

        public ResultCode Handshake(string hostName, byte[] alpnWire = null)
        {
            StartSslOperation();
            try
            {
                string sniHost = RetrieveHostName(hostName);

                // [Nextendo] 证书校验：重定向的任天堂主机名只信 Nextendo 根（S2A.Services.Online.NextendoCertificates）；
                //   其它主机保持平台默认（系统信任链）。未接 Nextendo 时回调为 null。
                RemoteCertificateValidationCallback validation = null;

                if (S2AHooks.NextendoValidateCertificate != null)
                {
                    validation = (_, certificate, chain, errors) => S2AHooks.NextendoValidateCertificate(sniHost, certificate, chain, errors);
                }

                _stream = new SslStream(new NetworkStream(((DefaultSocket)((ManagedSocket)Socket).Socket).BaseSocket, false), false, validation, null);

                // [Nextendo] ALPN：NEX（马 8 / 斯普拉遁 2 的 PRUDP over WebSocket）必须 http/1.1；
                //   NPLN（斯普拉遁 3 等 gRPC）必须 h2，按游戏自己请求的列表来。会话地址 SNI 是 gs.nintendo.net，也要算 NPLN。
                List<SslApplicationProtocol> protocols = new() { SslApplicationProtocol.Http11 };
                bool nplnHost = sniHost != null &&
                    (sniHost.Contains("npln", StringComparison.OrdinalIgnoreCase) ||
                     sniHost.Contains("gs.nintendo.net", StringComparison.OrdinalIgnoreCase));

                if (nplnHost)
                {
                    List<SslApplicationProtocol> requested = ParseAlpnWire(alpnWire);

                    if (requested.Count > 0)
                    {
                        protocols = requested;
                    }
                }

                SslClientAuthenticationOptions options = new()
                {
                    TargetHost = sniHost,
                    EnabledSslProtocols = TranslateSslVersion(_sslVersion),
                    CertificateRevocationCheckMode = System.Security.Cryptography.X509Certificates.X509RevocationMode.NoCheck,
                    RemoteCertificateValidationCallback = validation,
                    ApplicationProtocols = protocols,
                };

                _stream.AuthenticateAsClient(options);

                return ResultCode.Success;
            }
            catch (Exception exception) when (exception is AuthenticationException or IOException or SocketException)
            {
                return TranslateHandshakeException(exception);
            }
            finally
            {
                EndSslOperation();
            }
        }

        private static ResultCode TranslateHandshakeException(Exception exception)
        {
            // SslStream may wrap the socket error in both authentication and I/O exceptions.
            // Handshake is forced blocking, so a timeout stays Timeout even for a nonblocking guest socket.
            for (Exception current = exception; current != null; current = current.InnerException)
            {
                if (current is SocketException socketException)
                {
                    return socketException.SocketErrorCode switch
                    {
                        SocketError.ConnectionReset => ResultCode.ConnectionReset,
                        SocketError.TimedOut => ResultCode.Timeout,
                        _ => ResultCode.ConnectionAbort,
                    };
                }
            }

            return ResultCode.ConnectionAbort;
        }

        public ResultCode Peek(out int peekCount, Memory<byte> buffer)
        {
            // NOTE: We cannot support that on .NET SSL API.
            // As Nintendo's curl implementation detail check if a connection is alive via Peek, we just return that it would block to let it know that it's alive.
            peekCount = -1;

            return ResultCode.WouldBlock;
        }

        public int Pending()
        {
            // Unsupported
            return 0;
        }

        private bool TryTranslateWinSockError(bool isBlocking, WsaError error, out ResultCode resultCode)
        {
            switch (error)
            {
                case WsaError.WSAETIMEDOUT:
                    resultCode = isBlocking ? ResultCode.Timeout : ResultCode.WouldBlock;
                    return true;
                case WsaError.WSAECONNABORTED:
                    resultCode = ResultCode.ConnectionAbort;
                    return true;
                case WsaError.WSAECONNRESET:
                    resultCode = ResultCode.ConnectionReset;
                    return true;
                default:
                    resultCode = ResultCode.Success;
                    return false;
            }
        }

        public ResultCode Read(out int readCount, Memory<byte> buffer)
        {
            if (!Socket.Poll(0, SelectMode.SelectRead))
            {
                readCount = -1;

                return ResultCode.WouldBlock;
            }

            StartSslReadOperation();

            try
            {
                readCount = _stream.Read(buffer.Span);
            }
            catch (IOException exception)
            {
                readCount = -1;

                if (exception.InnerException is SocketException socketException)
                {
                    WsaError socketErrorCode = (WsaError)socketException.SocketErrorCode;

                    if (TryTranslateWinSockError(_isBlockingSocket, socketErrorCode, out ResultCode result))
                    {
                        return result;
                    }
                    else
                    {
                        throw socketException;
                    }
                }
                else
                {
                    throw;
                }
            }
            finally
            {
                EndSslReadOperation();
            }

            return ResultCode.Success;
        }

        public ResultCode Write(out int writtenCount, ReadOnlyMemory<byte> buffer)
        {
            if (!Socket.Poll(0, SelectMode.SelectWrite))
            {
                writtenCount = 0;

                return ResultCode.WouldBlock;
            }

            StartSslOperation();

            try
            {
                _stream.Write(buffer.Span);
            }
            catch (IOException exception)
            {
                writtenCount = -1;

                if (exception.InnerException is SocketException socketException)
                {
                    WsaError socketErrorCode = (WsaError)socketException.SocketErrorCode;

                    if (TryTranslateWinSockError(_isBlockingSocket, socketErrorCode, out ResultCode result))
                    {
                        return result;
                    }
                    else
                    {
                        throw socketException;
                    }
                }
                else
                {
                    throw;
                }
            }
            finally
            {
                EndSslOperation();
            }

            // .NET API doesn't provide the size written, assume all written.
            writtenCount = buffer.Length;

            return ResultCode.Success;
        }

        public ResultCode GetServerCertificate(string hostname, Span<byte> certificates, out uint storageSize, out uint certificateCount)
        {
            byte[] rawCertData = _stream.RemoteCertificate.GetRawCertData();

            storageSize = (uint)rawCertData.Length;
            certificateCount = 1;

            if (rawCertData.Length > certificates.Length)
            {
                return ResultCode.CertBufferTooSmall;
            }

            rawCertData.CopyTo(certificates);

            return ResultCode.Success;
        }

        public void Dispose()
        {
            _bsdContext.CloseFileDescriptor(SocketFd);
        }
    }
}
