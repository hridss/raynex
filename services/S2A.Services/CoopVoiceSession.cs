// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using Ryujinx.Common;
using System;
using System.Threading.Tasks;

namespace S2A.Services
{
    public enum CoopVoiceState { Disabled, AwaitingPermission, Enabled, Muted, Closed }

    // 服务层的米数档位，不直接当成房规位域解码。
    public enum CoopVoiceRange { Meters15 = 15, Meters30 = 30, Meters60 = 60, Global = -1 }

    // 每房间提供一个尚未打开设备的后端。权限询问不能占用设备，Open 成功才转移所有权。
    // 调用由会话串行化。设备回调只与后端队列交互，不回调会话，不在这里等待网络或用户输入。
    public interface ICoopVoiceBackend
    {
        ValueTask<bool> RequestMicrophonePermissionAsync();
        ICoopMicrophone OpenMicrophone();
        ICoopVoiceSlot OpenVoiceSlot();
    }

    public interface ICoopMicrophone : IDisposable
    {
        // 返回有效的 PCM16 样本数，暂无数据返回 0。Dispose 停止采集并归还麦克风。
        int Read(Span<short> samples);
    }

    public interface ICoopVoiceSlot : IDisposable
    {
        // 同步消费或复制 PCM，Dispose 丢弃本房间的收发和播放队列，归还语音槽。
        void Send(ReadOnlySpan<short> samples);
        void Play(ReadOnlySpan<short> samples, float gain);
    }

    // 同一进程的分屏玩家共用首席的设备。房间拥有会话，退出时 Dispose。
    // 采集和播放都用进房时返回的实例，旧房的迟到帧不能借用新房的设备。
    public sealed class CoopVoiceSession : IDisposable
    {
        private static readonly object Gate = new();
        private static CoopVoiceSession _current;
        private readonly ICoopVoiceBackend _backend;
        private object _pending;
        private ICoopMicrophone _microphone;
        private ICoopVoiceSlot _slot;

        // OnRequest 的回调跨局保留，只登记一次，不捕获已退出的房间。
        static CoopVoiceSession() => S2AShutdown.OnRequest(OnShutdown);

        private static void OnShutdown()
        {
            lock (Gate)
            {
                var session = _current;
                _current = null;
                session?.Abort();
            }
        }

        private CoopVoiceSession(ICoopVoiceBackend backend) => _backend = backend;

        public static CoopVoiceSession EnterRoom(ICoopVoiceBackend backend)
        {
            ArgumentNullException.ThrowIfNull(backend);
            lock (Gate)
            {
                if (S2AShutdown.Requested) throw new InvalidOperationException("正在收局，无法建立语音会话");
                _current?.Dispose();
                return _current = new CoopVoiceSession(backend);
            }
        }

        public CoopVoiceState State
        {
            get
            {
                lock (Gate)
                {
                    if (_current != this) return CoopVoiceState.Closed;
                    if (_pending != null) return CoopVoiceState.AwaitingPermission;
                    if (_slot == null) return CoopVoiceState.Disabled;
                    return _microphone == null ? CoopVoiceState.Muted : CoopVoiceState.Enabled;
                }
            }
        }

        // 仅由首席玩家主动开启。权限对话框可跨越关闭、重开或切房，回执只属于发起它的那次请求。
        public async ValueTask<bool> EnableAsync(int localPlayerIndex = 0)
        {
            object request = new();
            bool granted;
            try
            {
                ValueTask<bool> permission;
                lock (Gate)
                {
                    if (localPlayerIndex != 0 || _current != this || S2AShutdown.Requested || _pending != null) return false;
                    if (_slot != null) return true;
                    // 先登记再调权限 UI，弹窗期间同步触发的停用也能使本次请求失效。
                    _pending = request;
                    permission = _backend.RequestMicrophonePermissionAsync();
                }
                granted = await permission.ConfigureAwait(false);
            }
            catch
            {
                lock (Gate)
                {
                    if (_pending == request) _pending = null;
                }
                throw;
            }

            lock (Gate)
            {
                if (_pending != request) return false;
                _pending = null;
                if (!granted || S2AShutdown.Requested) return false;

                try
                {
                    _microphone = OpenMicrophone();
                    _slot = _backend.OpenVoiceSlot() ?? throw new InvalidOperationException("未取得语音槽");
                    return true;
                }
                catch { Abort(); throw; }
            }
        }

        private ICoopMicrophone OpenMicrophone() =>
            _backend.OpenMicrophone() ?? throw new InvalidOperationException("未取得麦克风");

        public void SetMicrophoneMuted(bool muted)
        {
            lock (Gate)
            {
                if (muted) _pending = null;
                if (_slot == null || S2AShutdown.Requested) return;
                try
                {
                    if (muted) ReleaseMicrophone();
                    else _microphone ??= OpenMicrophone();
                }
                catch { Abort(); throw; }
            }
        }

        public bool CaptureAndSend(Span<short> buffer)
        {
            lock (Gate)
            {
                if (_microphone == null || _slot == null || buffer.IsEmpty || S2AShutdown.Requested) return false;
                try
                {
                    int count = _microphone.Read(buffer);
                    if (count == 0) return false;
                    _slot.Send(buffer[..count]);
                    return true;
                }
                catch { Abort(); throw; }
            }
        }

        // 同区线性衰减，到边界归零。全域只取消距离限制，不解除跨区和逐人静音。
        public static float PlaybackGain(bool muted, bool sameArea, float distanceMeters,
            CoopVoiceRange range = CoopVoiceRange.Meters30)
        {
            if (muted || !sameArea || !float.IsFinite(distanceMeters) || distanceMeters < 0) return 0;
            return range switch
            {
                CoopVoiceRange.Global => 1,
                CoopVoiceRange.Meters15 or CoopVoiceRange.Meters30 or CoopVoiceRange.Meters60 =>
                    Math.Max(0, 1 - distanceMeters / (float)range),
                _ => 0,
            };
        }

        public bool Play(ReadOnlySpan<short> samples, bool muted, bool sameArea, float distanceMeters,
            CoopVoiceRange range = CoopVoiceRange.Meters30)
        {
            lock (Gate)
            {
                if (_slot == null || samples.IsEmpty || S2AShutdown.Requested) return false;
                float gain = PlaybackGain(muted, sameArea, distanceMeters, range);
                if (gain == 0) return false;
                try
                {
                    _slot.Play(samples, gain);
                    return true;
                }
                catch { Abort(); throw; }
            }
        }

        private void ReleaseMicrophone()
        {
            var microphone = _microphone;
            _microphone = null;
            microphone?.Dispose();
        }

        public void Disable()
        {
            lock (Gate) DisableLocked();
        }

        private void DisableLocked()
        {
            _pending = null;
            var slot = _slot;
            _slot = null;
            try { ReleaseMicrophone(); }
            finally { slot?.Dispose(); }
        }

        // 保留最初的采集、传输或播放异常。单独报告释放失败。
        private void Abort()
        {
            try { DisableLocked(); }
            catch (Exception e) { Red.Report("联机语音释放失败", e.GetType().Name, allowFailFast: false); }
        }

        public void Dispose()
        {
            lock (Gate)
            {
                if (_current != this) return;
                _current = null;
                DisableLocked();
            }
        }
    }
}
