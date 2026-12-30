/**
* @file teleport.h
* The teleporter, and the zones that each player has visited.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*
* All rights reserved.  See license for complete information.
*/
#ifndef _TELEPORT_H_
#define _TELEPORT_H_

void visit_zone(struct char_data *ch);
bool has_visited_zone(const struct char_data *ch, zone_vnum zone);
void save_visited_zones(FILE *fl, const struct char_data *ch);
void load_visited_zones(FILE *fl, struct char_data *ch);
bool use_teleporter(struct char_data *ch, char *argument);

#endif /* _TELEPORT_H_ */
