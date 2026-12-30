#5300
The fall from the pyramid - 5307~
2 g 100
~
* The fall takes nine tenths of your health, and you land at the bottom.
wait 3 sec
set target %self.people%
while %target%
  set next %target.next_in_room%
  if !%target.is_pc%
    %teleport% %target% 5301
  elseif %target.level% < 31
    set hurt %target.hitp%
    eval hurt %hurt% * 9 / 10
    %send% %target% You land in the sand. Your hat comes down a moment later.
    %teleport% %target% 5301
    %force% %target% look
    if %hurt% > 0
      %damage% %target% %hurt%
    end
  end
  set target %next%
done
~
#5301
Snake Bite - 00, 01~
0 k 5
~
%send% %actor% %self.name% bites you!
%echoaround% %actor% %self.name% bites %actor.name%.
dg_cast 'poison' %actor%
~
#5302
Wizard - 5311~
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
    if %actor.align% > 0
      dg_cast 'dispel good' %actor%
    else
      dg_cast 'dispel evil' %actor%
    end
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
#5303
Thief - 5304, 5305~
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
#5304
Efreeti Fire Breathing - 5309~
0 k 5
~
%send% %actor% You are engulfed in fire as %self.name% breathes on you.
%echoaround% %actor% %self.name% engulfs %actor.name% with a hot breath of fire.
eval fire_damage %actor.level%
%damage% %actor% %fire_damage% fire
~
#5305
Healing Sphinx - 5313-16~
0 b 10
~
* This is required because a random trig does not have an actor.
set actor %random.char%
* only continue if an actor is defined.
if %actor%
  * if they have lost more than half their hitpoints heal em
  if %actor.hitp% < %actor.maxhitp% / 2
    wait 1 sec
    say You are injured, let me help.
    wait 2 sec
    %echoaround% %actor% %self.name% lays %self.hisher% hands on %actor.name%'s wounds and bows %actor.hisher% head in concentration.
    %send% %actor% %self.name% lays %self.hisher% hands on your wounds and bows %actor.hisher% head in concentration.
    dg_cast 'heal' %actor%
  end
end
~
#5306
Watcher's small talk~
0 b 2
~
switch %random.3%
  case 1
    say Halt! Are you a thief, or have you come about the smell?
  break
  case 2
    emote sweeps some dust to one side, and it comes back.
  break
  case 3
    say They've asked for breakfast. There's nothing in the rules about breakfast.
  break
done
~
#5307
Mummy's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote groans. It goes up at the end, like a question.
  break
  case 2
    emote points at your boots, and at itself, and at the door, and groans.
  break
done
~
#5308
Efreeti's small talk~
0 b 3
~
switch %random.2%
  case 1
    say UNTIL. It says 'until'. What sort of a word is THAT?
  break
  case 2
    emote puts another flame on the fire.
  break
done
~
#5309
Djinn's small talk~
0 b 4
~
switch %random.3%
  case 1
    say A sandwich? A pony? I do a very nice pony. Nobody ever wants the pony.
  break
  case 2
    emote floats around the vault once, and comes back.
  break
  case 3
    %echo% The walls sigh, and a voice says, 'HE'S BEEN AT IT ALL NIGHT.'
  break
done
~
#5310
Hieracosphinx's small talk~
0 b 2
~
switch %random.2%
  case 1
    say What's yellow, and... and it's got... Oh! I HAD it!
  break
  case 2
    emote says a riddle to itself, very quietly, and gets it wrong.
  break
done
~
#5311
Gynosphinx's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Is it a door? Is it the MOON? Don't tell me! DO tell me.
  break
  case 2
    emote bites her pencil, and it breaks.
  break
done
~
#5312
Criosphinx's small talk~
0 b 3
~
switch %random.2%
  case 1
    say What gets broken if you only say its name?
  break
  case 2
    emote waits, and smiles a little, and lets it be quiet.
  break
done
~
#5313
Androsphinx's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Sit UP. Wings in. What do we say to visitors? We say, 'You may pass, IF.'
  break
  case 2
    emote looks down the hall for a pupil, and marks another nought.
  break
done
~
#5314
Great sphinx's small talk~
0 b 4
~
switch %random.2%
  case 1
    say I used to tell them that it would be over one day. It was a great comfort to them.
  break
  case 2
    %echo% The sand sings a little, as the great sphinx breathes out.
  break
done
~
#5315
Ramses' small talk~
0 b 4
~
switch %random.3%
  case 1
    say Have they gone? Did you see a boat?
  break
  case 2
    emote stands up very straight, and opens his eyes a bit wider.
  break
  case 3
    say I'm not tired. I was asked to say that.
  break
done
~
$~
