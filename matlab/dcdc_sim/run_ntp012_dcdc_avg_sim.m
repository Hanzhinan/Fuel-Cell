% run_ntp012_dcdc_avg_sim
% 一键运行 NTP012_DCDC_Avg_Run_v1，并输出关键统计指标。

bdclose('all');
scriptDir = fileparts(mfilename('fullpath'));
cd(scriptDir);
ntp012_init_params;
load_system('NTP012_DCDC_Avg_Run_v1');
simOut = sim('NTP012_DCDC_Avg_Run_v1');

sim_vout = simOut.get('sim_vout');
sim_iin = simOut.get('sim_iin');
sim_duty = simOut.get('sim_duty');
sim_state = simOut.get('sim_state');
sim_error = simOut.get('sim_error');
sim_pfm = simOut.get('sim_pfm');
sim_iin_ctrl = simOut.get('sim_iin_ctrl');
avgWindow1ms = max(1, round(0.001 / ntp012_param.Ts));
avgWindow500ms = max(1, round(0.5 / ntp012_param.Ts));

fprintf('VOUT_MAX = %.3f V\n', max(sim_vout));
fprintf('VOUT_END = %.3f V\n', sim_vout(end));
fprintf('IIN_RAW_MAX  = %.3f A\n', max(sim_iin));
fprintf('IIN_CTRL_MAX = %.3f A\n', max(sim_iin_ctrl));
fprintf('IIN_RAW_1MS_AVG_MAX  = %.3f A\n', max(movmean(sim_iin, avgWindow1ms)));
fprintf('IIN_CTRL_1MS_AVG_MAX = %.3f A\n', max(movmean(sim_iin_ctrl, avgWindow1ms)));
fprintf('IIN_RAW_500MS_AVG_MAX  = %.3f A\n', max(movmean(sim_iin, avgWindow500ms)));
fprintf('IIN_CTRL_500MS_AVG_MAX = %.3f A\n', max(movmean(sim_iin_ctrl, avgWindow500ms)));
fprintf('DUTY_MAX = %.3f\n', max(sim_duty));
fprintf('DUTY_END = %.3f\n', sim_duty(end));
fprintf('STATE_END= %.0f\n', sim_state(end));
fprintf('ERROR_END= %.0f\n', sim_error(end));
fprintf('PFM_ACTIVE_COUNT = %d\n', nnz(sim_pfm > 0.5));

pfmFirstIndex = find(sim_pfm > 0.5, 1, 'first');
if isempty(pfmFirstIndex)
    fprintf('PFM_FIRST_TIME = --\n');
else
    fprintf('PFM_FIRST_TIME = %.4f s\n', (pfmFirstIndex - 1) * ntp012_param.Ts);
end

save('E:/NTP012_mini/matlab/dcdc_sim/NTP012_DCDC_Avg_Run_v1_result.mat', ...
     'sim_vout', 'sim_iin', 'sim_iin_ctrl', 'sim_duty', 'sim_state', 'sim_error', 'sim_pfm', 'ntp012_param');

close_system('NTP012_DCDC_Avg_Run_v1', 0);
