#3100
Cafe Owner Small Talk - 3100~
0 b 3
~
switch %random.3%
  case 1
    say Sit anywhere you like, love. Not that table. That one is Old Tom's.
  break
  case 2
    emote tops up a cup before anybody asks.
  break
  case 3
    say He pays, he tips, he is very polite. I am not going to be the one to tell him.
  break
done
~
#3101
Sexton Small Talk - 3101~
0 b 3
~
switch %random.3%
  case 1
    say Four times I have buried him. Lovely man. Always helps me fill it in.
  break
  case 2
    emote blows on his tea.
  break
  case 3
    say I don't mind the digging. I mind the waving.
  break
done
~
#3102
Chief Guard Small Talk - 3102~
0 b 3
~
switch %random.3%
  case 1
    say Walking home is not a crime! I have checked!
  break
  case 2
    emote slams a drawer, and opens it again.
  break
  case 3
    say No, I will not write 'came back' on the form. There is no box for it.
  break
done
~
#3103
Secretary Small Talk - 3104~
0 b 3
~
switch %random.3%
  case 1
    say Sorry, but the Mayor is extremely busy today.
  break
  case 2
    emote blots a letter and adds it to the pile.
  break
  case 3
    say Please have a seat in the meantime. No, not that one. He has been waiting since the last Mayor.
  break
done
~
#3104
Town Crier Small Talk - 3106~
0 b 3
~
switch %random.3%
  case 1
    say Hear ye... oh, I can't. Hear ye...
  break
  case 2
    emote blows his nose on a list of names.
  break
  case 3
    say I read out her name on Monday. On Tuesday she corrected my pronunciation.
  break
done
~
#3105
Cafe Owner Notices A Path - 3100~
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
  say Sit with Old Tom, love. You two will have plenty to talk about.
else
  say Sit anywhere, love. Only, don't say anything to Old Tom. He might listen to you.
end
~
#3106
Sexton Notices A Path - 3101~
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
  say One foot in and one foot out. I wouldn't know how deep to dig.
elseif %actor.path% == Yielded
  emote looks %actor.name% up and down.
  say I won't measure you. You would only get up again.
else
  say If you have a minute, there is a fellow I keep burying. He might stay down if you asked.
end
~
#3107
Town Crier Notices A Path - 3106~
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
  emote runs a finger down his list of names, and stops.
  say I have read you out already, %actor.name%. I did it very well.
else
  emote runs a finger down his list of names, and runs it down again.
  say You were here, %actor.name%. Your name has gone from the page. That never happens.
end
~
$~
