.bail on

install json; load json;
install icu; load icu; -- timezone support
load google_calendar;

set variable default_window_length = interval '14 days';
set variable default_window_start = today();

attach 'me' as calendar (
  type google_calendar,
  auth_token_cmd getenv('GOOGLE_OAUTH_TOKEN_CMD'),
  default_window_start getvariable('default_window_start'),
  default_window_length getvariable('default_window_length'),
  default_calendars [getvariable('src_cal_id'), getvariable('dst_cal_id')]
);

create temporary view src as
  from calendar.events
  where calendar_id = getvariable('src_cal_id')
;

create function self_status(src) as
  (from json_each(src.attendees) select value where (value->'self') = 'true')->>'responseStatus';
;

create function should_replicate(src) as
  src.status is distinct from 'cancelled'
  and self_status(src) is distinct from 'declined'
  and not src.all_day
;

create function as_replica_from(event_id, cal_id) as 'replica' || md5(cal_id) || md5(event_id);

create function is_replica(event_id) as event_id like 'replica%';

create function is_replica_from(event_id, cal_id) as event_id like 'replica' || md5(cal_id) || '%';
