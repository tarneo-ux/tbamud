#6400
Near Death Trap - 6406~
0 g 100
~
* Near Death Trap stuns actor
wait 5 sec
%send% %actor% %self.name% cackles at your stupidity for entering %self.hisher% domain.
wait 2 sec
%send% %actor% %self.name% makes a slight gesture with %self.hisher% right hand.
set stunned %actor.hitp%
%damage% %actor% %stunned%
~
#6401
Goat's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote eats a bit of the scenery.
  break
  case 2
    emote looks at the drop behind you, and then at you, and goes on chewing.
  break
done
~
#6402
Bad Feeling's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Was it the stove? I'm sure it was the stove.
  break
  case 2
    emote carries a candle to the window, and back again.
  break
  case 3
    say He'll be up in a minute. He only went to the door.
  break
done
~
#6403
Demon's small talk~
0 b 3
~
switch %random.2%
  case 1
    emote kicks the wall. The dent pops out again with a cheerful little noise.
  break
  case 2
    say ROT! Go on! Just a BIT!
  break
done
~
#6404
Small god's small talk~
0 b 3
~
switch %random.3%
  case 1
    say Enough. Enough. ENOUGH.
  break
  case 2
    emote walks around the inside of the lines, putting his feet in his own footprints.
  break
  case 3
    say There is another one now. A big one. I can hear it shouting.
  break
done
~
$~
