/**
* @file train.h
* Commands for skills and feats: seeing them, choosing them and using them.
*
* Part of the core tbaMUD source code distribution, which is a derivative
* of, and continuation of, CircleMUD.
*/
#ifndef _TRAIN_H_
#define _TRAIN_H_

ACMD(do_expertise);
ACMD(do_feats);
ACMD(do_metamagic);
#define SCMD_METAMAGIC    0
#define SCMD_METAPSIONIC  1
ACMD(do_powerattack);
ACMD(do_skills);
ACMD(do_train);

#endif /* _TRAIN_H_ */
