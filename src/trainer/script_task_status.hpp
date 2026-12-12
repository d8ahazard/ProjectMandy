// SPDX-License-Identifier: GPL-3.0-or-later
// Original lifecycle observations, not another title's task-status enum.
#pragma once
namespace mandy {
inline bool script_task_terminal(int status){return status==7||status==8||status==10;}
inline bool script_task_finished_record(int status){return status==8||status==10;}
inline bool script_task_registered(int status){return status==0||status==1||status==2||status==6;}
inline bool script_task_running_or_scheduled(int status){return status==1||status==2||status==6;}
}
