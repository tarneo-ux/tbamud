#3500
Dump - 3578~
2 h 100
~
%echo% %object.shortdesc% vanishes in a puff of smoke!
%send% %actor% You are awarded for outstanding performance.
%echoaround% %actor% %actor.name% has been awarded for being a good citizen.
eval value %object.cost% / 10
%purge% %object%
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
~
#3501
Goblin's small talk~
0 b 3
~
switch %random.4%
  case 1
    say Too bright. Too BRIGHT.
  break
  case 2
    emote yawns, and hits himself on the head with his club.
  break
  case 3
    say Is it night? Is it PROPER night?
  break
  case 4
    emote mumbles, 'Four hundred and one sheep, four hundred and two...'
  break
done
~
#3502
Goblin leader's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Forty winks. That is all I ask. I would settle for ten.
  break
  case 2
    say Orcs took the good caves. The light took the rest.
  break
  case 3
    say We did not touch that wagon. We left FLOWERS.
  break
done
~
#3503
Innkeeper's small talk~
0 b 3
~
switch %random.4%
  case 1
    say The first man holds the net. The second man holds the pie.
  break
  case 2
    emote polishes a glass, holds it up to the light and polishes it again.
  break
  case 3
    say One goblin came in and asked for a dark room. Paid for it, too. Slept like a baby.
  break
  case 4
    say It'll pick up again. It always picks up again.
  break
done
~
#3504
Bard's small talk~
0 b 3
~
switch %random.4%
  case 1
    emote hums a jolly tune, and claps a hand over his own mouth.
  break
  case 2
    say One evening, they told me. ONE EVENING.
  break
  case 3
    say Don't ask me to play. I might not be able to stop.
  break
  case 4
    say The cake. Did you ever look at the cake?
  break
done
~
#3505
Dark horseman's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Shut the lid. Somebody shut the lid.
  break
  case 2
    emote starts to nod off, and jerks awake with a gasp.
  break
  case 3
    say We should have left it on the wagon.
  break
done
~
#3506
Small boy's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Father said that we weren't to look in the crates.
  break
  case 2
    say The riders had black horses. They went down the trail, that way.
  break
  case 3
    emote spins his gyroscope, and watches it until it stops.
  break
done
~
#3507
Dark horseman falls - 3507~
0 f 100
~
* Everyone who is there when a horseman falls can tell the small boy (3504).
set person %self.room.people%
while %person%
  set next_person %person.next_in_room%
  if %person.is_pc%
    set beat_dark_horseman 1
    remote beat_dark_horseman %person.id%
  end
  set person %next_person%
done
~
#3508
Small boy gives his toy - 3504~
0 g 100
~
* A player who has beaten a dark horseman (3507) gets the gyroscope (3508).
if !%actor.is_pc%
  halt
end
if !%actor.varexists(beat_dark_horseman)%
  halt
end
rdelete beat_dark_horseman %actor.id%
wait 1 sec
if %actor.room% != %self.room%
  set beat_dark_horseman 1
  remote beat_dark_horseman %actor.id%
  halt
end
say You got one of them. You did, didn't you?
wait 2 sec
if %actor.room% != %self.room%
  set beat_dark_horseman 1
  remote beat_dark_horseman %actor.id%
  halt
end
say This is for you. It stops if you let it. That's the good part.
%load% obj 3508 %actor% inv
%send% %actor% The small boy gives you a small toy gyroscope.
%echoaround% %actor% The small boy gives %actor.name% a small toy gyroscope.
~
$~
