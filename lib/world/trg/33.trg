#3300
Pit with spikes - 3372~
2 g 100
~
* The spikes take nine tenths of your health. You can climb back up.
wait 2 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if %target.is_pc% && %target.level% < 31
    set hurt %target.hitp%
    eval hurt %hurt% * 9 / 10
    %send% %target% You land on the spikes! It hurts nearly everywhere. There are steps in the wall. Climb UP!
    if %hurt% > 0
      %damage% %target% %hurt%
    end
  end
  set target %next%
done
~
#3301
Farmer's small talk~
0 b 1
~
switch %random.3%
  case 1
    say Shocking thing, about the smith. This very morning!
  break
  case 2
    say Nice day. I said so to my wife. I say so most days.
  break
  case 3
    emote looks at the sun, and it hasn't moved.
  break
done
~
#3302
Aglandiir's small talk~
0 b 3
~
switch %random.3%
  case 1
    say You may look. Not at the sword. At me. All right, at both.
  break
  case 2
    emote turns his head to the left, where the light is better.
  break
  case 3
    say The smith and I had a small disagreement. He'll be here any minute.
  break
done
~
#3303
Salle's small talk~
0 b 3
~
switch %random.3%
  case 1
    emote wipes her sword from end to end, and looks at the cloth. It is clean.
  break
  case 2
    say I leave in the morning.
  break
  case 3
    say If you've come to ask, then ask. Nobody does.
  break
done
~
#3304
Duwick's small talk~
0 b 3
~
switch %random.3%
  case 1
    say What's five hundred into twenty-seven? No reason. HA HA!
  break
  case 2
    emote laughs, and stops, and looks at the knife, and laughs.
  break
  case 3
    say The old man made us TEA. Can you believe it? Tea!
  break
done
~
#3305
Innkeeper's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Room, food, or a bit of both? The lady by the fire is leaving today.
  break
  case 2
    emote winds the clock. It goes on saying ten past nine.
  break
done
~
#3306
Bandit's small talk~
0 b 1
~
switch %random.2%
  case 1
    say We're sharing it out TODAY! I'm getting a cow.
  break
  case 2
    emote counts on his fingers, and gets to a different number.
  break
done
~
#3307
Captive miner's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Is it Friday? We get paid on Friday.
  break
  case 2
    emote hits the rock twice, and the other one answers.
  break
  case 3
    say They don't know that we're gone. That's the worst of it.
  break
done
~
#3308
Cyclops's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Hold still. No, the OTHER one of you.
  break
  case 2
    emote throws a rock at you. It lands in the next valley.
  break
done
~
$~
