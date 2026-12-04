# Research

Every page below was opened on 2026-12-03, unless it says otherwise.

## Is there a need?

- In a survey of 200 clinicians, 9 to 10 percent of patients trained on a power wheelchair found daily use extremely hard or impossible. Asked about steering and maneuvering, they said 40 percent found it difficult or impossible. It covers many disabilities, not only tremor, and is from 2000. ([Fehr and others, 2000](https://pubmed.ncbi.nlm.nih.gov/10917267/))
- A review says normal controls can handle small tremor, but not larger tremor. It also says some makers call a sensitivity setting "tremor damping", although it does not filter a tremor frequency. ([PMC2788504](https://pmc.ncbi.nlm.nih.gov/articles/PMC2788504/))
- About 24.9 million people had essential tremor in 2020, by one estimate. The range is wide: 9.5 to 70.9 million. Most do not use a wheelchair. ([PMC8035980](https://pmc.ncbi.nlm.nih.gov/articles/PMC8035980/))
- Parkinson's tremor is about 4 to 6 times a second. Essential tremor is about 4 to 10. ([AAFP](https://www.aafp.org/pubs/afp/issues/2003/1015/p1545.html))
- In a survey of 723 wheelchair users with spinal cord injury, power chair users reported more repairs than manual chair users. ([PMC4886332](https://pmc.ncbi.nlm.nih.gov/articles/PMC4886332/))

## What exists already

We did not invent tremor filtering or collision avoidance for wheelchairs.

- **LUCI** adds collision avoidance, drop-off protection and tip alerts to a power chair. The driver stays in control. ([New Mobility](https://newmobility.com/luci-brings-automated-safety-features-to-power-wheelchairs/))
- **Braze Mobility** adds obstacle sensors that warn with light, sound, and vibration. ([United Spinal](https://unitedspinal.org/?p=248108))
- Researchers have simulated tremor filtering together with safety limits on a joystick-driven wheelchair. ([Meyer and others, 2014](https://docs.lib.purdue.edu/ses2014/dandc/gdc/7))
- Permission that expires is an old idea, used in dead-man switches and watchdogs. Other entries in this hackathon use it too, for example a [road-entry permit](https://github.com/jiarong0423/ephemeral-v2v-qnx). [Bridle](https://github.com/codewithemmax/bridle) puts a safety gate between an AI and a simulated robot arm.

What we add is a design where the AI is not trusted, motor permission runs out by itself, and the operating system decides who may command the motor. We publish the faults we tried.

## QNX documentation

- [Abilities reference](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.security.system/topic/manual/abilities_reference.html): what `network/jailroot` and the other network permissions control.
- [Network privilege control](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.io_sock/topic/overview_Abilities.html).
