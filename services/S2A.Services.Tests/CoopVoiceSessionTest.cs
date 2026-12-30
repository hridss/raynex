// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 S2Arm contributors
using Ryujinx.Common;
using System;
using System.Threading.Tasks;

namespace S2A.Services.Tests
{
    static class CoopVoiceSessionTest
    {
        private sealed class Backend : ICoopVoiceBackend
        {
            public int Requests, Opens, Slots, MicReleases, SlotReleases, Reads, Sends, Plays;
            public float Gain;
            public bool Grant = true;
            public TaskCompletionSource<bool> Prompt;
            public Action OnRequest;
            public string Failure;

            public ValueTask<bool> RequestMicrophonePermissionAsync()
            {
                Requests++;
                OnRequest?.Invoke();
                Fail("permission");
                return Prompt == null ? new(Grant) : new(Prompt.Task);
            }

            public ICoopMicrophone OpenMicrophone()
            {
                Fail("open");
                Opens++;
                return new Microphone(this);
            }

            public ICoopVoiceSlot OpenVoiceSlot()
            {
                Fail("slot");
                Slots++;
                return new Slot(this);
            }

            private void Fail(string step)
            {
                if (Failure == step) throw new InvalidOperationException(step);
            }

            private sealed class Microphone(Backend owner) : ICoopMicrophone
            {
                public int Read(Span<short> samples)
                {
                    owner.Reads++;
                    owner.Fail("read");
                    samples[0] = 42;
                    return 1;
                }

                public void Dispose()
                {
                    owner.MicReleases++;
                    owner.Fail("releaseMic");
                }
            }

            private sealed class Slot(Backend owner) : ICoopVoiceSlot
            {
                public void Send(ReadOnlySpan<short> samples)
                {
                    owner.Sends++;
                    if (samples is not [42]) throw new InvalidOperationException("送出了未采集的尾部");
                    owner.Fail("send");
                }

                public void Play(ReadOnlySpan<short> samples, float gain)
                {
                    owner.Plays++;
                    owner.Gain = gain;
                    owner.Fail("play");
                }

                public void Dispose()
                {
                    owner.SlotReleases++;
                    owner.Fail("releaseSlot");
                }
            }
        }

        [SoloTest("--coop-voice")]
        private static int Run()
        {
            int bad = 0;
            void Check<T>(string name, T expected, T actual)
            {
                bool ok = Equals(expected, actual);
                Console.WriteLine($"{(ok ? "✓" : "✗")} {name}  {expected} → {actual}");
                if (!ok) bad++;
            }

            short[] frame = [1, 2, 3];
            var device = new Backend();
            using var voice = CoopVoiceSession.EnterRoom(device);
            Check("进房默认关闭", CoopVoiceState.Disabled, voice.State);
            Check("关闭时不采集", false, voice.CaptureAndSend(frame));
            Check("关闭时不播放", false, voice.Play(frame, false, true, 0));
            voice.Disable();
            voice.SetMicrophoneMuted(false);
            Check("未启用时权限/麦克风/语音槽/读/发/播", (0, 0, 0, 0, 0, 0),
                (device.Requests, device.Opens, device.Slots, device.Reads, device.Sends, device.Plays));
            Check("显式启用", true, voice.EnableAsync().GetAwaiter().GetResult());
            Check("已启用时再次启用", true, voice.EnableAsync().GetAwaiter().GetResult());
            Check("权限/麦克风/语音槽仅各一次", (1, 1, 1), (device.Requests, device.Opens, device.Slots));
            Check("采集并发送有效样本", true, voice.CaptureAndSend(frame));
            Check("同区默认 30 米内播放", true, voice.Play(frame, false, true, 15));
            Check("读/发/播/增益", (1, 1, 1, 0.5f), (device.Reads, device.Sends, device.Plays, device.Gain));
            voice.Disable();
            voice.Disable();
            Check("停用后状态/麦克风释放/语音槽释放", (CoopVoiceState.Disabled, 1, 1),
                (voice.State, device.MicReleases, device.SlotReleases));
            Check("停用后迟到帧不收发", (false, false), (voice.CaptureAndSend(frame), voice.Play(frame, false, true, 0)));
            Check("停用后调用计数不变", (1, 1, 1), (device.Reads, device.Sends, device.Plays));

            var denied = new Backend { Grant = false };
            using var second = CoopVoiceSession.EnterRoom(denied);
            Check("分屏次席不单开设备", false, second.EnableAsync(localPlayerIndex: 1).GetAwaiter().GetResult());
            Check("权限拒绝", false, second.EnableAsync().GetAwaiter().GetResult());
            Check("只询问一次且不打开设备", (CoopVoiceState.Disabled, 1, 0, 0),
                (second.State, denied.Requests, denied.Opens, denied.Slots));
            denied.Grant = true;
            Check("再次显式授权", true, second.EnableAsync().GetAwaiter().GetResult());
            second.SetMicrophoneMuted(true);
            second.SetMicrophoneMuted(true);
            Check("本地静音释放麦克风并停止读发", (CoopVoiceState.Muted, false, 1, 0, 0),
                (second.State, second.CaptureAndSend(frame), denied.MicReleases, denied.Reads, denied.Sends));
            Check("本地静音仍可听队友", true, second.Play(frame, false, true, 0));
            second.SetMicrophoneMuted(false);
            Check("取消静音复用语音槽", (true, 2, 1), (second.CaptureAndSend(frame), denied.Opens, denied.Slots));
            Check("静音队友", false, second.Play(frame, true, true, 0));
            Check("跨区", false, second.Play(frame, false, false, 0));
            Check("恰到默认边界", false, second.Play(frame, false, true, 30));
            Check("越界", false, second.Play(frame, false, true, 31));
            Check("无效距离", false, second.Play(frame, false, true, float.NaN));
            Check("过滤的帧未交给设备", 1, denied.Plays);
            Check("15 米档", 0.5f, CoopVoiceSession.PlaybackGain(false, true, 7.5f, CoopVoiceRange.Meters15));
            Check("60 米档", 0.75f, CoopVoiceSession.PlaybackGain(false, true, 15, CoopVoiceRange.Meters60));
            Check("全域同区", 1f, CoopVoiceSession.PlaybackGain(false, true, 1000, CoopVoiceRange.Global));
            Check("全域跨区", 0f, CoopVoiceSession.PlaybackGain(false, false, 0, CoopVoiceRange.Global));
            Check("负距离", 0f, CoopVoiceSession.PlaybackGain(false, true, -1));

            var pending = new Backend { Prompt = new() };
            using var third = CoopVoiceSession.EnterRoom(pending);
            Check("切房释放旧设备且新房默认关", (CoopVoiceState.Closed, 2, 1, CoopVoiceState.Disabled),
                (second.State, denied.MicReleases, denied.SlotReleases, third.State));
            Check("旧房不能重开", false, second.EnableAsync().GetAwaiter().GetResult());
            Check("旧房迟到播放被丢弃", false, second.Play(frame, false, true, 0));
            var oldGrant = third.EnableAsync();
            Check("等待授权时不占设备", (CoopVoiceState.AwaitingPermission, 0, 0),
                (third.State, pending.Opens, pending.Slots));
            Check("授权期间帧不收发", (false, false), (third.CaptureAndSend(frame), third.Play(frame, false, true, 0)));
            third.Disable();
            var oldPrompt = pending.Prompt;
            pending.Prompt = new();
            var newGrant = third.EnableAsync();
            oldPrompt.SetResult(true);
            Check("上次迟到授权不能影响本次请求", (false, CoopVoiceState.AwaitingPermission, 0, 0),
                (oldGrant.GetAwaiter().GetResult(), third.State, pending.Opens, pending.Slots));
            third.Dispose();
            pending.Prompt.SetResult(true);
            Check("退出后授权失效", (false, CoopVoiceState.Closed, 0, 0),
                (newGrant.GetAwaiter().GetResult(), third.State, pending.Opens, pending.Slots));

            // 权限 UI 可能在返回异步操作之前就触发关闭。
            var interrupted = new Backend();
            using var interruptedRoom = CoopVoiceSession.EnterRoom(interrupted);
            interrupted.OnRequest = interruptedRoom.Disable;
            Check("授权入口同步关闭后不重开", (false, CoopVoiceState.Disabled, 0, 0),
                (interruptedRoom.EnableAsync().GetAwaiter().GetResult(), interruptedRoom.State, interrupted.Opens, interrupted.Slots));

            var promptError = new Backend { Prompt = new() };
            using var retry = CoopVoiceSession.EnterRoom(promptError);
            var opening = retry.EnableAsync();
            promptError.Prompt.SetException(new InvalidOperationException("prompt"));
            string promptFailure = null;
            try { opening.GetAwaiter().GetResult(); }
            catch (InvalidOperationException e) { promptFailure = e.Message; }
            Check("异步权限异常回到关闭", ("prompt", CoopVoiceState.Disabled, 0, 0),
                (promptFailure, retry.State, promptError.Opens, promptError.Slots));
            promptError.Prompt = null;
            Check("异常后可再次显式开启", true, retry.EnableAsync().GetAwaiter().GetResult());
            retry.Dispose();
            retry.Dispose();
            Check("退出两次只释放一次", (CoopVoiceState.Closed, 1, 1),
                (retry.State, promptError.MicReleases, promptError.SlotReleases));

            foreach (string failure in new[] { "permission", "open", "slot", "read", "send", "play", "releaseMic", "releaseSlot" })
            {
                var failing = new Backend { Failure = failure };
                using var room = CoopVoiceSession.EnterRoom(failing);
                string error = null;
                try
                {
                    room.EnableAsync().GetAwaiter().GetResult();
                    room.CaptureAndSend(frame);
                    room.Play(frame, false, true, 0);
                    if (failure.StartsWith("release", StringComparison.Ordinal)) room.Disable();
                }
                catch (InvalidOperationException e) { error = e.Message; }
                int mics = failure is "permission" or "open" ? 0 : 1;
                int slots = failure is "permission" or "open" or "slot" ? 0 : 1;
                Check($"{failure} 异常传出且立即释放", (failure, CoopVoiceState.Disabled, mics, slots),
                    (error, room.State, failing.MicReleases, failing.SlotReleases));
                room.Disable();
                Check($"{failure} 后再关无重复释放", (mics, slots), (failing.MicReleases, failing.SlotReleases));
            }

            var last = new Backend();
            using var active = CoopVoiceSession.EnterRoom(last);
            active.EnableAsync().GetAwaiter().GetResult();
            try
            {
                S2AShutdown.Request();
                S2AShutdown.Request();
                Check("实际收局通知释放一次", (CoopVoiceState.Closed, 1, 1),
                    (active.State, last.MicReleases, last.SlotReleases));
            }
            finally { S2AShutdown.Reset(); }
            return bad == 0 ? 0 : 1;
        }
    }
}
