#28400
Near Death Trap Spikes - 28499~
2 g 100
~
* Near Death Trap stuns actor
wait 3 sec
set stunned %actor.hitp%
%damage% %actor% %stunned%
~
#28401
Undead Notice A Path - 28401, 28402~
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
  emote falls silent, and makes way for %actor.name%.
else
  emote shrieks, and claws at the light around %actor.name%.
end
~
#28402
Death Knight Notices A Path - 28409~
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
  say You knelt, and it let you stand. Pass.
else
  say That light. Put it out, or I will.
end
~
#28403
Citizens Notice A Path - 28417~
0 g 15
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
  emote falls to %self.hisher% knees in front of %actor.name%.
  say You let it in! Did it tell you why? It never told us why!
else
  emote covers %self.hisher% eyes.
  say Too bright! We had one like you before the fall. One was not enough.
end
~
#28404
Barkeep Notices A Path - 28416~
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
if %actor.class% == Monk || %actor.class% == Psion
  say Can't pick a side, friend? Then pick a stool.
elseif %actor.path% == Yielded
  say Most of my regulars made the same deal you did. Don't ask them how it is going.
else
  say We don't get your kind in here. The last one left a clean spot on the chair.
end
~
#28405
Shamus Notices A Path - 28400~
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
  say It is not too late for you, friend. I tell everyone that. One day I shall be right.
else
  emote stares at %actor.name%.
  say So it can be done! I have preached it for years, and I never quite believed it.
end
~
#28406
Evil Hunters Notice A Path - 28412, 28487~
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
  emote looks at %actor.name% for a long moment.
  say I came here to hunt what you bowed to. Do not stand between us.
else
  say Well met! Take the left side of the street, and I will take the right.
end
~
#28407
Avon Lady Notices A Path - 28418~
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
  say Goodness, you are pale, dear. I have a blush for that.
else
  say I can't sell you a thing, dear. You glow already.
end
~
#28408
Swordmaster Notices A Path - 28423~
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
  say You knelt too. Show me what it paid you.
else
  say You would not kneel. I have wondered what that would feel like.
end
~
$~
