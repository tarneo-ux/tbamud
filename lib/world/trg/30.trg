#3000
Mage Guildguard - 3024~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == south
  * Stop them if they are not the appropriate class.
  if %actor.class% != Magic User
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#3001
Cleric Guildguard - 3025~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == north
  * Stop them if they are not the appropriate class.
  if %actor.class% != Cleric
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#3002
Thief Guildguard - 3026~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == east
  * Stop them if they are not the appropriate class.
  if %actor.class% != Thief
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#3003
Warrior Guildguard - 3027~
0 q 100
~
* Check the direction the player must go to enter the guild.
if %direction% == east
  * Stop them if they are not the appropriate class.
  if %actor.class% != Warrior
    return 0
    %send% %actor% The guard humiliates you, and blocks your way.
    %echoaround% %actor% The guard humiliates %actor.name%, and blocks %actor.hisher% way.
  end
end
~
#3004
Dump - 3030~
2 h 100
~
%send% %actor% You are awarded for outstanding performance.
%echoaround% %actor% %actor.name% has been awarded for being a good citizen.
eval value %object.cost% / 10
if %value% > 50
  set value 50
elseif %value% < 1
  set value 1
end
if %actor.level% < 3
  nop %actor.exp(%value%)%
else
  nop %actor.gold(%value%)%
end
%purge% %object%
~
#3005
Stock Thief~
0 b 10
~
set actor %random.char%
if %actor%
  if %actor.is_pc% && %actor.gold%
    %send% %actor% You discover that %self.name% has %self.hisher% hands in your wallet.
    %echoaround% %actor% %self.name% tries to steal gold from %actor.name%.
    eval coins %actor.gold% * %random.10% / 100
    nop %actor.gold(-%coins%)%
    nop %self.gold(%coins%)%
  end
end
~
#3006
Stock Snake~
0 k 10
~
%send% %actor% %self.name% bites you!
%echoaround% %actor% %self.name% bites %actor.name%.
dg_cast 'poison' %actor%
~
#3007
Stock Magic User~
0 k 10
~
switch %actor.level%
  case 1
  case 2
  case 3
  break
  case 4
    dg_cast 'magic missile' %actor%
  break
  case 5
    dg_cast 'chill touch' %actor%
  break
  case 6
    dg_cast 'burning hands' %actor%
  break
  case 7
  case 8
    dg_cast 'shocking grasp' %actor%
  break
  case 9
  case 10
  case 11
    dg_cast 'lightning bolt' %actor%
  break
  case 12
    dg_cast 'color spray' %actor%
  break
  case 13
    dg_cast 'energy drain' %actor%
  break
  case 14
    dg_cast 'curse' %actor%
  break
  case 15
    dg_cast 'poison' %actor%
  break
  case 16
    dg_cast 'smite' %actor%
 break
  case 17
  case 18
    dg_cast 'call lightning' %actor%
  break
  case 19
  case 20
  case 21
  case 22
    dg_cast 'harm' %actor%
  break
  default
    dg_cast 'fireball' %actor%
  break
done
~
#3008
Near Death Trap~
2 g 100
~
* By Rumble of The Builder Academy    tbamud.com 9091
* Near Death Trap stuns actor
set stunned %actor.hitp%
%damage% %actor% %stunned%
%send% %actor% You are on the brink of life and death.
%send% %actor% The Gods must favor you this day.
~
#3009
Stock Cityguard - 3059, 60, 67~
0 b 50
~
if !%self.fighting%
  set actor %random.char%
  if %actor%
    if %actor.is_killer%
      emote screams 'HEY!!!  You're one of those PLAYER KILLERS!!!!!!'
      kill %actor.name%
    elseif %actor.is_thief%
      emote screams 'HEY!!!  You're one of those PLAYER THIEVES!!!!!!'
      kill %actor.name%
    elseif %actor.cha% < 6
      %send% %actor% %self.name% spits in your face.
      %echoaround% %actor% %self.name% spits in %actor.name%'s face.
    end
    if %actor.fighting%
      eval victim %actor.fighting%
      if %actor.align% < %victim.align% && %victim.align% >= 0
        emote screams 'PROTECT THE INNOCENT!  BANZAI!  CHARGE!  ARARARAGGGHH!'
        kill %actor.name%
      end
    end
  end
end
~
#3010
Stock Fido - 3062, 3066~
0 b 100
~
set inroom %self.room%
set item %inroom.contents%
while %item%
  * Target the next item in room. In case it is devoured.
  set next_item %item.next_in_list%
  * Check for a corpse. Corpse on TBA is vnum 65535. Stock is -1.
  if %item.vnum(65535)%
    emote savagely devours a corpse.
    %purge% %item%
    halt
  end
  set item %next_item%
  * Loop back
done
~
#3011
Stock Janitor - 3061, 3068~
0 b 100
~
eval inroom %self.room%
eval item %inroom.contents%
while %item%
  * Target the next item in room. In case it is picked up.
  set next_item %item.next_in_list%
* TODO: if %item.wearflag(take)%
  * Check for fountains and expensive items.
  if %item.type% != FOUNTAIN && %item.cost% <= 15
    take %item.name%
  end
  set item %next_item%
  * Loop back
done
~
#3015
Teleporter Recall and Return~
1 c 7
re~
* By Rumble of The Builder Academy    tbamud.com 9091
if %cmd% == recall
  eval teleporter_return_room %actor.room.vnum%
  remote  teleporter_return_room %actor.id%
  %send% %actor% You recall to safety.
  %echoaround% %actor% %actor.name% recalls.
  %teleport% %actor% 3001
  %force% %actor% look
  %echoaround% %actor% %actor.name% appears in the room.
elseif %cmd% == return
  %send% %actor% You return to your previous location.
  %echoaround% %actor% %actor.name% teleports out of the room.
  %teleport% %actor% %actor.teleporter_return_room%
  %force% %actor% look
  %echoaround% %actor% %actor.name% appears in the room.
else
  return 0
end
~
#3016
Kind Soul Gives Newbie Equipment~
0 g 100
~
* Below level 10, each class gets a weapon and a piece of armor of its own.  Both are
* newbie-only: they dissolve at level 10 (NEWBIE_LEVEL_LIMIT in utils.h).
if %actor.is_pc% && %actor.level% < 10
  wait 2 sec
  if !%actor% || %actor.room% != %self.room% || %actor.level% > 9
    halt
  end
  set place body
  set grip wield
  if %actor.class% == Warrior
    set weapon 3063
    set armor 3064
  elseif %actor.class% == Cleric
    set weapon 3065
    set armor 3066
  elseif %actor.class% == Thief
    set weapon 3067
    set armor 3068
  elseif %actor.class% == Spellblade
    set weapon 3016
    set armor 3017
  elseif %actor.class% == Runeguard
    * A shield instead of armor, because runes need one.
    set weapon 3018
    set armor 3019
    set place shield
  elseif %actor.class% == Paladin
    set weapon 3047
    set armor 3048
  elseif %actor.class% == Theurge
    set weapon 3049
    set armor 3079
  elseif %actor.class% == Reaver
    set weapon 3126
    set armor 3127
  elseif %actor.class% == Gravewarden
    set weapon 3128
    set armor 3129
  elseif %actor.class% == Nightblade
    set weapon 3134
    set armor 3135
  elseif %actor.class% == Inquisitor
    set weapon 3136
    set armor 3137
  elseif %actor.class% == Warlock
    set weapon 3142
    set armor 3143
  elseif %actor.class% == Dawncaller
    set weapon 3144
    set armor 3145
  elseif %actor.class% == Monk
    * Gloves, because they fight with bare hands.
    set weapon 3150
    set grip hands
    set armor 3151
  elseif %actor.class% == Psion
    set weapon 3152
    set armor 3153
  else
    set weapon 3069
    set armor 3072
  end
  if %actor.has_item(%weapon%)% && %actor.has_item(%armor%)%
    halt
  end
  say Let me see what I can find for you, %actor.name%.
  if !%actor.has_item(%weapon%)%
    %load% obj %weapon% %actor% %grip%
    %send% %actor% The kind soul gives you %self.lastloaded.shortdesc%.
  end
  if !%actor.has_item(%armor%)%
    %load% obj %armor% %actor% %place%
    %send% %actor% The kind soul gives you %self.lastloaded.shortdesc%.
  end
  wait 1 sec
  say They are only illusions, dear. They will keep you safe for now, but they fade to dust at level 10.
  say Find something real before then.
end
~
#3017
Mortal Greet~
2 s 100
~
* By Rumble of The Builder Academy    tbamud.com 9091
* TBA mortal greet and equip. New players start at level 0.
wait 1 sec
if %actor.level% == 0
  if !%actor.eq(*)%
    %load% obj 3037 %actor% light
    %load% obj 3083 %actor% rfinger
    %load% obj 3083 %actor% lfinger
    %load% obj 3082 %actor% neck1
    %load% obj 3082 %actor% neck2
    %load% obj 3040 %actor% body
    %load% obj 3076 %actor% head
    %load% obj 3080 %actor% legs
    %load% obj 3084 %actor% feet
    %load% obj 3071 %actor% hands
    %load% obj 3086 %actor% arms
    %load% obj 3042 %actor% shield
    %load% obj 3087 %actor% about
    %load% obj 3088 %actor% waist
    %load% obj 3089 %actor% rwrist
    %load% obj 3089 %actor% lwrist
    %load% obj 3021 %actor% wield
    %load% obj 3055 %actor% hold
  end
  if !%actor.has_item(3006)%
    %load% obj 3006 %actor% inv
  end
end
wait 3 sec
%zoneecho% 3001 A booming voice announces, 'Welcome %actor.name% to the realm!'
~
#3018
Baker Small Talk - 3001~
0 b 3
~
switch %random.3%
  case 1
    say That loaf on the top shelf? Do not eat it. It worries me.
  break
  case 2
    emote whistles, and turns a tray of pastries.
  break
  case 3
    say Bread is supposed to go stale. That is how you know it was bread.
  break
done
~
#3019
Grocer Small Talk - 3002~
0 b 3
~
switch %random.3%
  case 1
    say If you break it, you bought it. If it breaks you, I never sold it.
  break
  case 2
    emote moves a sack of flour, a barrel and a sleeping cat with one arm.
  break
  case 3
    say Everybody wants lanterns this month. Nobody will tell me why.
  break
done
~
#3020
Weaponsmith Small Talk - 3003~
0 b 3
~
switch %random.3%
  case 1
    say The pointed end goes in the other fellow. That is most of it, really.
  break
  case 2
    emote sucks a cut thumb.
  break
  case 3
    say Ask me about the axe on the ceiling. Not while you are under it, though.
  break
done
~
#3021
Armorer Small Talk - 3004~
0 b 3
~
switch %random.3%
  case 1
    say Buy the helmet. They always say they do not need the helmet.
  break
  case 2
    emote taps a dent out of a shield.
  break
  case 3
    say I had a man bring back his armor with a hole through the heart. He was wearing it.
  break
done
~
#3022
Receptionist Small Talk - 3005~
0 b 3
~
switch %random.3%
  case 1
    say Breakfast is at seven. Weapons stay off the table.
  break
  case 2
    emote counts the keys, frowns, and counts them again.
  break
  case 3
    say The guest in room seven? Still asleep. Since the spring. Paid in advance, though.
  break
done
~
#3023
Captain Stolar Small Talk - 3006~
0 b 3
~
switch %random.3%
  case 1
    say A raft will float. A canoe will float and go where you point it.
  break
  case 2
    emote squints at the river.
  break
  case 3
    say Fish are biting. They bite, you land them, you put them in the pan, and lately they still look at you.
  break
done
~
#3024
Postmaster Small Talk - 3010~
0 b 3
~
switch %random.3%
  case 1
    say Next! Oh. You are the only one here. Next!
  break
  case 2
    emote blows some dust off a letter and puts it back.
  break
  case 3
    say I had three letters today for people I went to the funeral of. They came in and signed for them.
  break
done
~
#3025
Kind Soul Small Talk - 3012~
0 b 3
~
switch %random.3%
  case 1
    say Sit down, dear. You look like you have been dead.
  break
  case 2
    emote folds a blanket.
  break
  case 3
    say You wake up every time, and nobody asks who is waking you. Have some soup.
  break
done
~
#3026
Bartender Small Talk - 3040~
0 b 3
~
switch %random.4%
  case 1
    say One more word about lights, and the next round is on whoever said it.
  break
  case 2
    emote slides a mug down the bar without looking.
  break
  case 3
    %echo% One of the regulars says, 'It was on the hill, plain as day. And my grandfather was standing in it.'
  break
  case 4
    %echo% One of the regulars says, 'Darklight, they call it. It is swamp gas.' Another says, 'We have no swamp.'
  break
done
~
#3027
Cold Room Keeper Small Talk - 3095~
0 b 3
~
switch %random.3%
  case 1
    say Speak quietly, please. They can't hear you, but I like it quiet.
  break
  case 2
    emote breathes on her fingers.
  break
  case 3
    say You will not age a day. That used to be the selling point.
  break
done
~
#3028
Crossed Paths Guildguard - 3035~
0 q 100
~
* Check which door the player goes for, and which class it belongs to.
if %direction% == north
  set class Spellblade
elseif %direction% == east
  set class Runeguard
elseif %direction% == west
  set class Paladin
elseif %direction% == up
  set class Theurge
else
  halt
end
if %actor.class% != %class%
  return 0
  %send% %actor% The gatekeeper shakes %self.hisher% head at you, and blocks your way.
  %echoaround% %actor% The gatekeeper shakes %self.hisher% head at %actor.name%, and blocks %actor.hisher% way.
end
~
#3029
Landing Below Guildguard - 3038~
0 q 100
~
* Check which door the player goes for, and which class it belongs to.
if %direction% == west
  set class Reaver
elseif %direction% == east
  set class Gravewarden
elseif %direction% == north
  set class Nightblade
elseif %direction% == south
  set class Inquisitor
else
  halt
end
if %actor.class% != %class%
  return 0
  %send% %actor% The silent doorkeeper raises a hand, and you find that you have stopped.
  %echoaround% %actor% The silent doorkeeper raises a hand, and %actor.name% stops short.
end
~
#3030
Lowest Landing Guildguard - 3050~
0 q 100
~
* Check which door the player goes for, and which class it belongs to.
if %direction% == west
  set class Warlock
elseif %direction% == east
  set class Dawncaller
elseif %direction% == north
  set class Monk
elseif %direction% == south
  set class Psion
else
  halt
end
if %actor.class% != %class%
  return 0
  %send% %actor% The patient doorkeeper puts a foot across the way, and looks up at you.
  %echoaround% %actor% The patient doorkeeper puts a foot across %actor.name%'s way.
end
~
#3031
Kind Soul Notices A Path - 3012~
0 g 100
~
* What they make of how somebody answered the darklight.
if %actor.path% == None
  halt
end
* Once a day for each person: noticed lists the ids of those who came by today.
if %today% != %time.day%
  set today %time.day%
  set noticed ,
  global today
end
if %noticed% /= ,%actor.id%,
  halt
end
set noticed %noticed%%actor.id%,
global noticed
if %actor.path% == Yielded
  say Oh, you are cold, dear. You let it in. Well, there is still soup, and it is still hot.
else
  say Look at you, dear. In one side and out the other. Sit down, there is soup.
end
~
#3032
City Watch Notices A Path - 3059, 60, 67~
0 g 25
~
* What they make of how somebody answered the darklight.
if %actor.path% == None
  halt
end
* Once a day for each person: noticed lists the ids of those who came by today.
if %today% != %time.day%
  set today %time.day%
  set noticed ,
  global today
end
if %noticed% /= ,%actor.id%,
  halt
end
set noticed %noticed%%actor.id%,
global noticed
if %actor.path% == Yielded
  emote watches %actor.name% closely, with one hand on %self.hisher% weapon.
  say We know what you are. Keep it outside the walls.
else
  emote stands up straighter, and salutes %actor.name%.
  say The night shift goes quicker when one of you is in town.
end
~
#3033
Baker Notices A Path - 3001~
0 g 100
~
* What they make of how somebody answered the darklight.
if %actor.path% == None
  halt
end
* Once a day for each person: noticed lists the ids of those who came by today.
if %today% != %time.day%
  set today %time.day%
  set noticed ,
  global today
end
if %noticed% /= ,%actor.id%,
  halt
end
set noticed %noticed%%actor.id%,
global noticed
if %actor.path% == Yielded
  emote moves so that the counter is between him and %actor.name%.
  say I sell bread. If you eat something else now, I do not want to know.
else
  say Stand by the dough a moment, would you? It rises better with one of you in the room.
end
~
#3034
Priests' Guildmaster Notices A Path - 3021~
0 g 100
~
* What they make of how somebody answered the darklight.
if %actor.path% == None
  halt
end
* Once a day for each person: noticed lists the ids of those who came by today.
if %today% != %time.day%
  set today %time.day%
  set noticed ,
  global today
end
if %noticed% /= ,%actor.id%,
  halt
end
set noticed %noticed%%actor.id%,
global noticed
if %actor.path% == Yielded
  emote stops praying, looks at %actor.name%, and starts again from the beginning. Louder.
else
  emote bows his head to %actor.name%.
  say Thirty years I have asked for a sign. You might have knocked.
end
~
#3035
Bartender Notices A Path - 3040~
0 g 100
~
* What they make of how somebody answered the darklight.
if %actor.path% == None
  halt
end
* Once a day for each person: noticed lists the ids of those who came by today.
if %today% != %time.day%
  set today %time.day%
  set noticed ,
  global today
end
if %noticed% /= ,%actor.id%,
  halt
end
set noticed %noticed%%actor.id%,
global noticed
if %actor.path% == Yielded
  say You pay like everyone else, and you leave the regulars with a pulse.
else
  say No glowing at the bar. People come in here to sit in the dark.
end
~
#3036
Beggar Notices A Path - 3065~
0 g 100
~
* What they make of how somebody answered the darklight.
if %actor.path% == None
  halt
end
* Once a day for each person: noticed lists the ids of those who came by today.
if %today% != %time.day%
  set today %time.day%
  set noticed ,
  global today
end
if %noticed% /= ,%actor.id%,
  halt
end
set noticed %noticed%%actor.id%,
global noticed
if %actor.path% == Yielded
  emote picks up her cup, and holds it in both hands until %actor.name% looks away.
else
  say No, keep your coins. You mind the dark, I mind the corner, and we are even.
end
~
#3037
Fido Notices A Path - 3062~
0 g 50
~
* What they make of how somebody answered the darklight.
if %actor.path% == None
  halt
end
* Once a day for each person: noticed lists the ids of those who came by today.
if %today% != %time.day%
  set today %time.day%
  set noticed ,
  global today
end
if %noticed% /= ,%actor.id%,
  halt
end
set noticed %noticed%%actor.id%,
global noticed
if %actor.path% == Yielded
  emote flattens its ears, and backs away from %actor.name%.
else
  emote wags its tail at %actor.name%, and drops something awful as a gift.
end
~
#3099
Test~
2 b 1
~
%zoneecho% 3001 You hear a loud --=BOOM=--,
~
$~
