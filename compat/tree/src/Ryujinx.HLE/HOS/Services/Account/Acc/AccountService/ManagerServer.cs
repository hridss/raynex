using Ryujinx.Common.Logging;
using Ryujinx.HLE.HOS.Kernel.Threading;
using Ryujinx.HLE.HOS.Services.Account.Acc.AsyncContext;
using Ryujinx.HLE.HOS.Services.Account.Acc.Types;
using System;
using System.Threading;
using System.Threading.Tasks;

namespace Ryujinx.HLE.HOS.Services.Account.Acc.AccountService
{
    class ManagerServer
    {
#pragma warning disable IDE0052 // Remove unread private member
        private readonly UserId _userId;
#pragma warning restore IDE0052

        public ManagerServer(UserId userId)
        {
            _userId = userId;
        }

        // 接了 Nextendo 账号（S2AHooks.NextendoLinked）时按在线语义回答；没接时保持上游的离线语义（没有绑定网络账号）。
        public ResultCode CheckAvailability(ServiceCtx context)
        {
            if (S2AHooks.NextendoLinked)
            {
                return ResultCode.Success;
            }

            // 真机码未查到，按离线语义假设：没有绑定网络账号。
            return ResultCode.NetworkServiceAccountRegistrationRequired;
        }

        public ResultCode GetAccountId(ServiceCtx context)
        {
            if (S2AHooks.NextendoLinked)
            {
                // 游戏的 NEX LoginEx 用户名就是这个 id：Nextendo 的账号 PID，跨启动 / 跨设备一致（好友关系跟着账号走）。
                context.ResponseData.Write((long)S2AHooks.NextendoPid);

                return ResultCode.Success;
            }

            // 真机码未查到，按离线语义假设：没有绑定网络账号，不写虚构账号 ID。
            return ResultCode.NetworkServiceAccountRegistrationRequired;
        }

        public ResultCode EnsureIdTokenCacheAsync(ServiceCtx context, out IAsyncContext asyncContext)
        {
            KEvent asyncEvent = new(context.Device.System.KernelContext);

            // 在线：令牌缓存由 Nextendo 会话提供（LoadIdTokenCache 现签现取），这里同步成功即可；
            //   离线：保持上游「同步返回对象、异步 GetResult 回错」。
            AsyncExecution asyncExecution = S2AHooks.NextendoLinked
                ? new AsyncExecution(asyncEvent)
                : new AsyncExecution(asyncEvent, ResultCode.NetworkServiceAccountRegistrationRequired);

            asyncExecution.Initialize(1000, EnsureIdTokenCacheAsyncImpl);

            asyncContext = new IAsyncContext(asyncExecution);

            // return ResultCode.NullObject if the IAsyncContext pointer is null. Doesn't occur in our case.

            return ResultCode.Success;
        }

        private async Task EnsureIdTokenCacheAsyncImpl(CancellationToken token)
        {
            // 真机的 BAAS 缓存落在 account:/ savedata；模拟器不落盘：令牌由 Nextendo 会话按进程号 / 版本现签（见 NextendoIdToken）。
            Logger.Stub?.PrintStub(LogClass.ServiceAcc);

            await Task.CompletedTask;
        }

        public ResultCode LoadIdTokenCache(ServiceCtx context)
        {
            byte[] tokenData;

            try
            {
                tokenData = S2AHooks.NextendoIdToken?.Invoke(
                    context.Device.Processes.ActiveApplication?.ProgramId ?? 0,
                    context.Device.Processes.ActiveApplication?.DisplayVersion);
            }
            catch (Exception)
            {
                // 签令牌失败（坏钥匙 / 配置损坏）不能把异常带进游戏线程：按「没有令牌」回真机错误，游戏走离线路径。
                return ResultCode.NetworkServiceAccountRegistrationRequired;
            }

            if (tokenData == null)
            {
                // 没接 Nextendo：不签发伪造的令牌。
                return ResultCode.NetworkServiceAccountRegistrationRequired;
            }

            if (context.Request.ReceiveBuff.Count == 0 ||
                context.Request.ReceiveBuff[0].Position == 0 ||
                context.Request.ReceiveBuff[0].Size < (ulong)tokenData.Length)
            {
                return ResultCode.InvalidIdTokenCacheBufferSize;
            }

            ulong bufferPosition = context.Request.ReceiveBuff[0].Position;
            ulong bufferSize = context.Request.ReceiveBuff[0].Size;

            if ((ulong)tokenData.Length > bufferSize)
            {
                return ResultCode.InvalidIdTokenCacheBufferSize;
            }

            context.Memory.Write(bufferPosition, tokenData);

            // 游戏把令牌当 C 字符串读：后面的字节清零，不留旧数据。
            if (bufferSize > (ulong)tokenData.Length)
            {
                context.Memory.Fill(bufferPosition + (ulong)tokenData.Length, bufferSize - (ulong)tokenData.Length, 0);
            }

            context.ResponseData.Write(tokenData.Length);

            return ResultCode.Success;
        }

        public ResultCode GetNintendoAccountUserResourceCacheForApplication(ServiceCtx context)
        {
            // 真机码未查到，按离线语义假设：不返回虚构账号与空资料。
            // TODO: Nextendo 在线模式下按 0x68 字节的 CachedNintendoAccountInfo 回（生日 / 国家），需要时再接。
            return ResultCode.NetworkServiceAccountRegistrationRequired;
        }

        public ResultCode StoreOpenContext(ServiceCtx context)
        {
            context.Device.System.AccountManager.StoreOpenedUsers();

            return ResultCode.Success;
        }

        public ResultCode LoadNetworkServiceLicenseKindAsync(ServiceCtx context, out IAsyncNetworkServiceLicenseKindContext asyncContext)
        {
            KEvent asyncEvent = new(context.Device.System.KernelContext);

            Logger.Stub?.PrintStub(LogClass.ServiceAcc);

            // 在线：Nextendo 账号视为已订阅 NSO（斯普拉遁 2 等读它判断在线会员）；离线保持上游的「未注册」。
            AsyncExecution asyncExecution = S2AHooks.NextendoLinked
                ? new AsyncExecution(asyncEvent)
                : new AsyncExecution(asyncEvent, ResultCode.NetworkServiceAccountRegistrationRequired);

            // NOTE: This is an extension of the data retrieved from the id token cache.
            asyncExecution.Initialize(1000, EnsureIdTokenCacheAsyncImpl);

            asyncContext = new IAsyncNetworkServiceLicenseKindContext(asyncExecution, S2AHooks.NextendoLinked ? NetworkServiceLicenseKind.Subscribed : null);

            // return ResultCode.NullObject if the IAsyncNetworkServiceLicenseKindContext pointer is null. Doesn't occur in our case.

            return ResultCode.Success;
        }
    }
}
