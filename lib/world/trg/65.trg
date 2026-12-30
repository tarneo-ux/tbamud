#6500
Magic User - 6502, 09, 16~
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
#6501
Cityguard - 6500~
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
#6502
Dwarf guard's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Nothing to see in the mine! There's hardly any coal. There's a NORMAL amount of coal.
  break
  case 2
    emote looks at a cart full of coal, and stands in front of it.
  break
done
~
#6503
Dwarf worker's small talk~
0 b 2
~
switch %random.2%
  case 1
    say I've got four hats now. You can't wear more than two.
  break
  case 2
    emote counts his money, and sighs, and counts it again.
  break
done
~
#6504
Wraith's small talk~
0 b 4
~
switch %random.3%
  case 1
    emote looks at the board, and then at you, and then at the board.
  break
  case 2
    emote moves a pawn, very slowly, and puts it back. It's your move.
  break
  case 3
    say Take all the time that you want.
  break
done
~
#6505
Lizard Gerald's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote looks at your hand, and then at the rest of your arm.
  break
  case 2
    emote lies down on his back, and waits. It's a trap.
  break
done
~
#6506
Miner's small talk~
0 b 2
~
switch %random.2%
  case 1
    emote swings his pick, and the coal comes down where it always does.
  break
  case 2
    say Ten feet! Same as yesterday. Good, isn't it? ISN'T it?
  break
done
~
#6507
Mine leader's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Ten barrels! Well done, everyone! What a surprise!
  break
  case 2
    emote does a sum on his fingers, and stops, and puts his hands in his pockets.
  break
done
~
#6508
Doctor's small talk~
0 b 3
~
switch %random.2%
  case 1
    say Does it hurt? It does? Well. It isn't going to get worse.
  break
  case 2
    emote washes his hands, and looks for something to dry them on, and washes them again.
  break
done
~
#6509
Dwarf's small talk~
0 b 1
~
switch %random.2%
  case 1
    emote yawns, and three other dwarves catch it.
  break
  case 2
    say Is it six? It must be six. He KICKS, you know.
  break
done
~
#6510
Mazekeeper's small talk~
0 b 4
~
switch %random.2%
  case 1
    say A mine has got to run OUT! That's what it's FOR!
  break
  case 2
    emote throws a dart at the picture of the Queen, and misses her by a hair, on purpose.
  break
done
~
#6511
Dwarf peon's small talk~
0 b 2
~
switch %random.2%
  case 1
    say Do I hold this end?
  break
  case 2
    emote waits. He's really very good at it.
  break
done
~
$~
