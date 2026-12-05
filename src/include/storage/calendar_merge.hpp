#pragma once

#include "duckdb/common/helper.hpp"
#include "duckdb/common/enums/merge_action_type.hpp"

namespace duckdb {
class ClientContext;
class PhysicalPlanGenerator;
class PhysicalOperator;
class LogicalMergeInto;
class BoundMergeIntoAction;
class MergeIntoOperator;
class CalendarTableEntry;

unique_ptr<MergeIntoOperator> PlanCalendarMergeIntoAction(ClientContext &context, LogicalMergeInto &op,
                                                          PhysicalPlanGenerator &planner, PhysicalOperator &plan,
                                                          MergeActionCondition condition, CalendarTableEntry &table,
                                                          BoundMergeIntoAction &action);

} // namespace duckdb
