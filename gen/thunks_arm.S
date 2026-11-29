/* gerado por thunks_arm.py a partir de thunks.S (x86) */
.syntax unified
.arm
.text
.weak func_00100280
.align 2
.type func_00100280, %function
func_00100280:
    b func_00100A50
    .ltorg
.weak Camera_SetMtx190
.align 2
.type Camera_SetMtx190, %function
Camera_SetMtx190:
    add r0, r0, #400
    b sceVu0CopyMatrix
    .ltorg
.weak Camera_SetMtx150
.align 2
.type Camera_SetMtx150, %function
Camera_SetMtx150:
    add r0, r0, #336
    b sceVu0CopyMatrix
    .ltorg
.weak Character_RememberPos
.align 2
.type Character_RememberPos, %function
Character_RememberPos:
    b Actor_RememberPos
    .ltorg
.weak Debilitas_DoorAnim
.align 2
.type Debilitas_DoorAnim, %function
Debilitas_DoorAnim:
    b Pursuer_DoorAnim
    .ltorg
.weak Debilitas_Stairs
.align 2
.type Debilitas_Stairs, %function
Debilitas_Stairs:
    b Pursuer_Stairs
    .ltorg
.weak Hewie_Deactivate
.align 2
.type Hewie_Deactivate, %function
Hewie_Deactivate:
    b Character_Deactivate
    .ltorg
.weak Kind14_Setup
.align 2
.type Kind14_Setup, %function
Kind14_Setup:
    b Pursuer_Setup
    .ltorg
.weak NPC_PickDestination
.align 2
.type NPC_PickDestination, %function
NPC_PickDestination:
    b Npc_HeadRandomRoom
    .ltorg
.weak func_00179AB0
.align 2
.type func_00179AB0, %function
func_00179AB0:
    b Pursuer_Setup
    .ltorg
.weak Fiona_Deactivate
.align 2
.type Fiona_Deactivate, %function
Fiona_Deactivate:
    b Character_Deactivate
    .ltorg
.weak Adx_SoundTick
.align 2
.type Adx_SoundTick, %function
Adx_SoundTick:
    b func_001CC5C8
    .ltorg
.weak func_001BE790
.align 2
.type func_001BE790, %function
func_001BE790:
    sub r0, r0, #24
    b Pads_dtor
    .ltorg
.weak func_001BF860
.align 2
.type func_001BF860, %function
func_001BF860:
    sub r0, r0, #292
    b MovieSys_dtor
    .ltorg
.weak func_001BF870
.align 2
.type func_001BF870, %function
func_001BF870:
    sub r0, r0, #12
    b MemCard_dtor
    .ltorg
.weak CharModel_Frame
.align 2
.type CharModel_Frame, %function
CharModel_Frame:
    b HumanModel_Frame
    .ltorg
.weak Model_SetMatrix
.align 2
.type Model_SetMatrix, %function
Model_SetMatrix:
    add r0, r0, #2000
    b sceVu0CopyMatrix
    .ltorg
.weak DogModel_Frame
.align 2
.type DogModel_Frame, %function
DogModel_Frame:
    b Model_Frame
    .ltorg
.weak Events_OpenMessage
.align 2
.type Events_OpenMessage, %function
Events_OpenMessage:
    ldr ip, =1800
    add r0, r0, ip
    b Task_Open
    .ltorg
.weak func_0020C1D0
.align 2
.type func_0020C1D0, %function
func_0020C1D0:
    sub r0, r0, #12
    b Events_ShowText
    .ltorg
.weak func_0020C1E0
.align 2
.type func_0020C1E0, %function
func_0020C1E0:
    sub r0, r0, #12
    b Events_ScriptRoom
    .ltorg
.weak func_0020C1F0
.align 2
.type func_0020C1F0, %function
func_0020C1F0:
    sub r0, r0, #12
    b Events_ThingPlace
    .ltorg
.weak func_0020C200
.align 2
.type func_0020C200, %function
func_0020C200:
    sub r0, r0, #12
    b Events_SetPoint
    .ltorg
.weak func_0020C210
.align 2
.type func_0020C210, %function
func_0020C210:
    sub r0, r0, #12
    b Events_NearestPoint
    .ltorg
.weak func_0020C220
.align 2
.type func_0020C220, %function
func_0020C220:
    sub r0, r0, #12
    b Events_CurrentBlock
    .ltorg
.weak func_0020C230
.align 2
.type func_0020C230, %function
func_0020C230:
    sub r0, r0, #12
    b Events_ClearBit
    .ltorg
.weak func_0020C240
.align 2
.type func_0020C240, %function
func_0020C240:
    sub r0, r0, #12
    b Events_SetBit
    .ltorg
.weak func_0020C250
.align 2
.type func_0020C250, %function
func_0020C250:
    sub r0, r0, #12
    b Events_TestBit
    .ltorg
.weak func_0020C260
.align 2
.type func_0020C260, %function
func_0020C260:
    sub r0, r0, #12
    b Events_CueMoved
    .ltorg
.weak func_0020C270
.align 2
.type func_0020C270, %function
func_0020C270:
    sub r0, r0, #12
    b Events_ScenePlaying
    .ltorg
.weak func_0020C280
.align 2
.type func_0020C280, %function
func_0020C280:
    sub r0, r0, #12
    b Events_DrawFade
    .ltorg
.weak func_0020C290
.align 2
.type func_0020C290, %function
func_0020C290:
    sub r0, r0, #12
    b Events_SetFadeColour
    .ltorg
.weak func_0020C2A0
.align 2
.type func_0020C2A0, %function
func_0020C2A0:
    sub r0, r0, #12
    b Events_Fade
    .ltorg
.weak func_0020C2B0
.align 2
.type func_0020C2B0, %function
func_0020C2B0:
    sub r0, r0, #12
    b Events_CloseMessage
    .ltorg
.weak func_0020C2C0
.align 2
.type func_0020C2C0, %function
func_0020C2C0:
    sub r0, r0, #12
    b Events_OpenMessage
    .ltorg
.weak func_0020C2D0
.align 2
.type func_0020C2D0, %function
func_0020C2D0:
    sub r0, r0, #12
    b Events_ScriptCharValue
    .ltorg
.weak func_0020C2E0
.align 2
.type func_0020C2E0, %function
func_0020C2E0:
    sub r0, r0, #12
    b Events_GetVar
    .ltorg
.weak func_0020C2F0
.align 2
.type func_0020C2F0, %function
func_0020C2F0:
    sub r0, r0, #12
    b Events_SetVar
    .ltorg
.weak func_0020C300
.align 2
.type func_0020C300, %function
func_0020C300:
    sub r0, r0, #12
    b Events_CharEnter
    .ltorg
.weak func_0020C310
.align 2
.type func_0020C310, %function
func_0020C310:
    sub r0, r0, #12
    b Events_Get703
    .ltorg
.weak func_0020C320
.align 2
.type func_0020C320, %function
func_0020C320:
    sub r0, r0, #12
    b Events_RoomPoint
    .ltorg
.weak func_0020C330
.align 2
.type func_0020C330, %function
func_0020C330:
    sub r0, r0, #12
    b Events_AreaMiddle
    .ltorg
.weak func_0020C340
.align 2
.type func_0020C340, %function
func_0020C340:
    sub r0, r0, #12
    b Events_GiveScript
    .ltorg
.weak func_0020C350
.align 2
.type func_0020C350, %function
func_0020C350:
    sub r0, r0, #12
    b Events_StartAction
    .ltorg
.weak func_0020C360
.align 2
.type func_0020C360, %function
func_0020C360:
    sub r0, r0, #12
    b Events_InArea
    .ltorg
.weak func_0020C370
.align 2
.type func_0020C370, %function
func_0020C370:
    sub r0, r0, #12
    b Events_CharInArea
    .ltorg
.weak func_0020C380
.align 2
.type func_0020C380, %function
func_0020C380:
    sub r0, r0, #12
    b Events_SetScript
    .ltorg
.weak func_0020C390
.align 2
.type func_0020C390, %function
func_0020C390:
    sub r0, r0, #12
    b Events_dtor
    .ltorg
.weak SndDriver_Block3D_thunk
.align 2
.type SndDriver_Block3D_thunk, %function
SndDriver_Block3D_thunk:
    sub r0, r0, #4
    b SndDriver_Block3D
    .ltorg
.weak SndDriver_PlayPlaced_thunk
.align 2
.type SndDriver_PlayPlaced_thunk, %function
SndDriver_PlayPlaced_thunk:
    sub r0, r0, #4
    b SndDriver_PlayPlaced
    .ltorg
.weak SndDriver_SendMaster_thunk
.align 2
.type SndDriver_SendMaster_thunk, %function
SndDriver_SendMaster_thunk:
    sub r0, r0, #4
    b SndDriver_SendMaster
    .ltorg
.weak SndDriver_SetMaster_thunk
.align 2
.type SndDriver_SetMaster_thunk, %function
SndDriver_SetMaster_thunk:
    sub r0, r0, #4
    b SndDriver_SetMaster
    .ltorg
.weak SndDriver_SetSound_thunk
.align 2
.type SndDriver_SetSound_thunk, %function
SndDriver_SetSound_thunk:
    sub r0, r0, #4
    b SndDriver_SetSound
    .ltorg
.weak SndDriver_PlayPositioned_thunk
.align 2
.type SndDriver_PlayPositioned_thunk, %function
SndDriver_PlayPositioned_thunk:
    sub r0, r0, #4
    b SndDriver_PlayPositioned
    .ltorg
.weak SndDriver_BankLoaded_thunk
.align 2
.type SndDriver_BankLoaded_thunk, %function
SndDriver_BankLoaded_thunk:
    sub r0, r0, #4
    b SndDriver_BankLoaded
    .ltorg
.weak SndDriver_StopVoices_thunk
.align 2
.type SndDriver_StopVoices_thunk, %function
SndDriver_StopVoices_thunk:
    sub r0, r0, #4
    b SndDriver_StopVoices
    .ltorg
.weak SndDriver_StopPlacedButBanks_thunk
.align 2
.type SndDriver_StopPlacedButBanks_thunk, %function
SndDriver_StopPlacedButBanks_thunk:
    sub r0, r0, #4
    b SndDriver_StopPlacedButBanks
    .ltorg
.weak SndDriver_StopPlaced_thunk
.align 2
.type SndDriver_StopPlaced_thunk, %function
SndDriver_StopPlaced_thunk:
    sub r0, r0, #4
    b SndDriver_StopPlaced
    .ltorg
.weak SndDriver_PlacedState_thunk
.align 2
.type SndDriver_PlacedState_thunk, %function
SndDriver_PlacedState_thunk:
    sub r0, r0, #4
    b SndDriver_PlacedState
    .ltorg
.weak SndDriver_BankFileLoaded_thunk
.align 2
.type SndDriver_BankFileLoaded_thunk, %function
SndDriver_BankFileLoaded_thunk:
    sub r0, r0, #4
    b SndDriver_BankFileLoaded
    .ltorg
.weak SndDriver_DropFile_thunk
.align 2
.type SndDriver_DropFile_thunk, %function
SndDriver_DropFile_thunk:
    sub r0, r0, #4
    b SndDriver_DropFile
    .ltorg
.weak SndDriver_CancelFile_thunk
.align 2
.type SndDriver_CancelFile_thunk, %function
SndDriver_CancelFile_thunk:
    sub r0, r0, #4
    b SndDriver_CancelFile
    .ltorg
.weak SndDriver_DropFiles_thunk
.align 2
.type SndDriver_DropFiles_thunk, %function
SndDriver_DropFiles_thunk:
    sub r0, r0, #4
    b SndDriver_DropFiles
    .ltorg
.weak SndDriver_LoadPart_thunk
.align 2
.type SndDriver_LoadPart_thunk, %function
SndDriver_LoadPart_thunk:
    sub r0, r0, #4
    b SndDriver_LoadPart
    .ltorg
.weak SndDriver_SetVolume_thunk
.align 2
.type SndDriver_SetVolume_thunk, %function
SndDriver_SetVolume_thunk:
    sub r0, r0, #4
    b SndDriver_SetVolume
    .ltorg
.weak SndDriver_GetVolume_thunk
.align 2
.type SndDriver_GetVolume_thunk, %function
SndDriver_GetVolume_thunk:
    sub r0, r0, #4
    b SndDriver_GetVolume
    .ltorg
.weak SndDriver_BankLoading_thunk
.align 2
.type SndDriver_BankLoading_thunk, %function
SndDriver_BankLoading_thunk:
    sub r0, r0, #4
    b SndDriver_BankLoading
    .ltorg
.weak SndDriver_TransferRunning_thunk
.align 2
.type SndDriver_TransferRunning_thunk, %function
SndDriver_TransferRunning_thunk:
    sub r0, r0, #4
    b SndDriver_TransferRunning
    .ltorg
.weak SndDriver_OutputMode_thunk
.align 2
.type SndDriver_OutputMode_thunk, %function
SndDriver_OutputMode_thunk:
    sub r0, r0, #4
    b SndDriver_OutputMode
    .ltorg
.weak SndDriver_SetOutputMode_thunk
.align 2
.type SndDriver_SetOutputMode_thunk, %function
SndDriver_SetOutputMode_thunk:
    sub r0, r0, #4
    b SndDriver_SetOutputMode
    .ltorg
.weak SndDriver_Unload_thunk
.align 2
.type SndDriver_Unload_thunk, %function
SndDriver_Unload_thunk:
    sub r0, r0, #4
    b SndDriver_Unload
    .ltorg
.weak SndDriver_Register_thunk
.align 2
.type SndDriver_Register_thunk, %function
SndDriver_Register_thunk:
    sub r0, r0, #4
    b SndDriver_Register
    .ltorg
.weak SndDriver_QueueSamples_thunk
.align 2
.type SndDriver_QueueSamples_thunk, %function
SndDriver_QueueSamples_thunk:
    sub r0, r0, #4
    b SndDriver_QueueSamples
    .ltorg
.weak SndDriver_SamplesNow_thunk
.align 2
.type SndDriver_SamplesNow_thunk, %function
SndDriver_SamplesNow_thunk:
    sub r0, r0, #4
    b SndDriver_SamplesNow
    .ltorg
.weak SndDriver_Sequence_thunk
.align 2
.type SndDriver_Sequence_thunk, %function
SndDriver_Sequence_thunk:
    sub r0, r0, #4
    b SndDriver_Sequence
    .ltorg
.weak SndDriver_Table_thunk
.align 2
.type SndDriver_Table_thunk, %function
SndDriver_Table_thunk:
    sub r0, r0, #4
    b SndDriver_Table
    .ltorg
.weak SndDriver_Header_thunk
.align 2
.type SndDriver_Header_thunk, %function
SndDriver_Header_thunk:
    sub r0, r0, #4
    b SndDriver_Header
    .ltorg
.weak SndDriver_SeqTempo_thunk
.align 2
.type SndDriver_SeqTempo_thunk, %function
SndDriver_SeqTempo_thunk:
    sub r0, r0, #4
    b SndDriver_SeqTempo
    .ltorg
.weak SndDriver_SetSeqTempo_thunk
.align 2
.type SndDriver_SetSeqTempo_thunk, %function
SndDriver_SetSeqTempo_thunk:
    sub r0, r0, #4
    b SndDriver_SetSeqTempo
    .ltorg
.weak SndDriver_SeqVolume_thunk
.align 2
.type SndDriver_SeqVolume_thunk, %function
SndDriver_SeqVolume_thunk:
    sub r0, r0, #4
    b SndDriver_SeqVolume
    .ltorg
.weak SndDriver_SetSeqVolume_thunk
.align 2
.type SndDriver_SetSeqVolume_thunk, %function
SndDriver_SetSeqVolume_thunk:
    sub r0, r0, #4
    b SndDriver_SetSeqVolume
    .ltorg
.weak SndDriver_SeqParam2_thunk
.align 2
.type SndDriver_SeqParam2_thunk, %function
SndDriver_SeqParam2_thunk:
    sub r0, r0, #4
    b SndDriver_SeqParam2
    .ltorg
.weak SndDriver_SeqParam1_thunk
.align 2
.type SndDriver_SeqParam1_thunk, %function
SndDriver_SeqParam1_thunk:
    sub r0, r0, #4
    b SndDriver_SeqParam1
    .ltorg
.weak SndDriver_SeqParam2B_thunk
.align 2
.type SndDriver_SeqParam2B_thunk, %function
SndDriver_SeqParam2B_thunk:
    sub r0, r0, #4
    b SndDriver_SeqParam2B
    .ltorg
.weak SndDriver_SeqParamPtr_thunk
.align 2
.type SndDriver_SeqParamPtr_thunk, %function
SndDriver_SeqParamPtr_thunk:
    sub r0, r0, #4
    b SndDriver_SeqParamPtr
    .ltorg
.weak SndDriver_SeqParam1B_thunk
.align 2
.type SndDriver_SeqParam1B_thunk, %function
SndDriver_SeqParam1B_thunk:
    sub r0, r0, #4
    b SndDriver_SeqParam1B
    .ltorg
.weak SndDriver_SeqRestart_thunk
.align 2
.type SndDriver_SeqRestart_thunk, %function
SndDriver_SeqRestart_thunk:
    sub r0, r0, #4
    b SndDriver_SeqRestart
    .ltorg
.weak SndDriver_SeqStop_thunk
.align 2
.type SndDriver_SeqStop_thunk, %function
SndDriver_SeqStop_thunk:
    sub r0, r0, #4
    b SndDriver_SeqStop
    .ltorg
.weak SndDriver_SeqPlay_thunk
.align 2
.type SndDriver_SeqPlay_thunk, %function
SndDriver_SeqPlay_thunk:
    sub r0, r0, #4
    b SndDriver_SeqPlay
    .ltorg
.weak SndDriver_StopSound_thunk
.align 2
.type SndDriver_StopSound_thunk, %function
SndDriver_StopSound_thunk:
    sub r0, r0, #4
    b SndDriver_StopSound
    .ltorg
.weak SndDriver_Play_thunk
.align 2
.type SndDriver_Play_thunk, %function
SndDriver_Play_thunk:
    sub r0, r0, #4
    b SndDriver_Play
    .ltorg
.weak SndDriver_StopMasks_thunk
.align 2
.type SndDriver_StopMasks_thunk, %function
SndDriver_StopMasks_thunk:
    sub r0, r0, #4
    b SndDriver_StopMasks
    .ltorg
.weak SndDriver_StopAll_thunk
.align 2
.type SndDriver_StopAll_thunk, %function
SndDriver_StopAll_thunk:
    sub r0, r0, #4
    b SndDriver_StopAll
    .ltorg
.weak SndDriver_dtor_thunk
.align 2
.type SndDriver_dtor_thunk, %function
SndDriver_dtor_thunk:
    sub r0, r0, #4
    b SndDriver_dtor
    .ltorg
.weak DebilitasModel_Frame
.align 2
.type DebilitasModel_Frame, %function
DebilitasModel_Frame:
    b HumanModel_Frame
    .ltorg
.weak HumanModel_Frame
.align 2
.type HumanModel_Frame, %function
HumanModel_Frame:
    b Model_Frame
    .ltorg
.weak func_00225680
.align 2
.type func_00225680, %function
func_00225680:
    sub r0, r0, #96
    b CamDirector_Set50
    .ltorg
.weak func_00225690
.align 2
.type func_00225690, %function
func_00225690:
    sub r0, r0, #96
    b CamDirector_NextSetup
    .ltorg
.weak func_002256A0
.align 2
.type func_002256A0, %function
func_002256A0:
    sub r0, r0, #96
    b CamDirector_FreeMode
    .ltorg
.weak func_002256B0
.align 2
.type func_002256B0, %function
func_002256B0:
    sub r0, r0, #96
    b EventCam_Set
    .ltorg
.weak func_002256C0
.align 2
.type func_002256C0, %function
func_002256C0:
    sub r0, r0, #96
    b CamDirector_HoldEffect1C
    .ltorg
.weak func_002256D0
.align 2
.type func_002256D0, %function
func_002256D0:
    sub r0, r0, #96
    b CamDirector_SetupChanged
    .ltorg
.weak func_002256E0
.align 2
.type func_002256E0, %function
func_002256E0:
    sub r0, r0, #96
    b CamDirector_SetSetup
    .ltorg
.weak func_002256F0
.align 2
.type func_002256F0, %function
func_002256F0:
    sub r0, r0, #96
    b CamDirector_Setup
    .ltorg
.weak func_00225700
.align 2
.type func_00225700, %function
func_00225700:
    sub r0, r0, #96
    b CamDirector_PathLength
    .ltorg
.weak func_00225710
.align 2
.type func_00225710, %function
func_00225710:
    sub r0, r0, #96
    b CamDirector_PathSeek
    .ltorg
.weak func_00225720
.align 2
.type func_00225720, %function
func_00225720:
    sub r0, r0, #96
    b CamDirector_Restart
    .ltorg
.weak func_00225730
.align 2
.type func_00225730, %function
func_00225730:
    sub r0, r0, #96
    b CamDirector_ModeEvent
    .ltorg
.weak func_00225740
.align 2
.type func_00225740, %function
func_00225740:
    sub r0, r0, #96
    b CamDirector_ModeDefault
    .ltorg
.weak func_00225750
.align 2
.type func_00225750, %function
func_00225750:
    sub r0, r0, #96
    b CamDirector_Follow
    .ltorg
.weak func_00225760
.align 2
.type func_00225760, %function
func_00225760:
    sub r0, r0, #96
    b CamDirector_dtor
    .ltorg
.weak MemCard_Shutdown
.align 2
.type MemCard_Shutdown, %function
MemCard_Shutdown:
    b sceMcEnd
    .ltorg
.weak func_00276858
.align 2
.type func_00276858, %function
func_00276858:
    b func_00275CB8
    .ltorg
.weak Pursuer_StateRootStep
.align 2
.type Pursuer_StateRootStep, %function
Pursuer_StateRootStep:
    b Character_RootMove
    .ltorg
.weak Pursuer_Deactivate
.align 2
.type Pursuer_Deactivate, %function
Pursuer_Deactivate:
    b Character_Deactivate
    .ltorg
.weak Pursuer_RememberPos
.align 2
.type Pursuer_RememberPos, %function
Pursuer_RememberPos:
    b Character_RememberPos
    .ltorg
.weak func_002A27D0
.align 2
.type func_002A27D0, %function
func_002A27D0:
    b func_002A2700
    .ltorg
.weak func_002A4900
.align 2
.type func_002A4900, %function
func_002A4900:
    b func_002A2700
    .ltorg
.weak Debilitas3_DoorAnim
.align 2
.type Debilitas3_DoorAnim, %function
Debilitas3_DoorAnim:
    b Pursuer_DoorAnim
    .ltorg
.weak Debilitas3_Stairs
.align 2
.type Debilitas3_Stairs, %function
Debilitas3_Stairs:
    b Pursuer_Stairs
    .ltorg
.weak CreatureBase_Cleanup
.align 2
.type CreatureBase_Cleanup, %function
CreatureBase_Cleanup:
    b Actor_Cleanup
    .ltorg
.weak CreatureBase_Setup
.align 2
.type CreatureBase_Setup, %function
CreatureBase_Setup:
    b Character_Reset
    .ltorg
.weak Kind08_Setup
.align 2
.type Kind08_Setup, %function
Kind08_Setup:
    b Pursuer_Setup
    .ltorg
.weak DaniellaModel_Frame
.align 2
.type DaniellaModel_Frame, %function
DaniellaModel_Frame:
    b Model_Release
    .ltorg
.weak RiccardoModel_Frame
.align 2
.type RiccardoModel_Frame, %function
RiccardoModel_Frame:
    b Model_Release
    .ltorg
.weak EventHumanModel_Frame
.align 2
.type EventHumanModel_Frame, %function
EventHumanModel_Frame:
    b CharModel_Frame
    .ltorg
.weak FionaModel_SetVector
.align 2
.type FionaModel_SetVector, %function
FionaModel_SetVector:
    add r0, r0, #5952
    b sceVu0CopyVector
    .ltorg
.weak FionaModel_Frame
.align 2
.type FionaModel_Frame, %function
FionaModel_Frame:
    b Model_Release
    .ltorg
.weak Debilitas2_DoorAnim
.align 2
.type Debilitas2_DoorAnim, %function
Debilitas2_DoorAnim:
    b Pursuer_DoorAnim
    .ltorg
.weak Debilitas2_Stairs
.align 2
.type Debilitas2_Stairs, %function
Debilitas2_Stairs:
    b Pursuer_Stairs
    .ltorg
.weak func_00308FE0
.align 2
.type func_00308FE0, %function
func_00308FE0:
    b Pursuer_Setup
    .ltorg
.weak func_0030D9E0
.align 2
.type func_0030D9E0, %function
func_0030D9E0:
    b Model_Release
    .ltorg
.weak Lorenzo2Model_Frame
.align 2
.type Lorenzo2Model_Frame, %function
Lorenzo2Model_Frame:
    b Model_Release
    .ltorg
.weak LorenzoModel_Frame
.align 2
.type LorenzoModel_Frame, %function
LorenzoModel_Frame:
    b Model_Release
    .ltorg
.weak func_00311AD0
.align 2
.type func_00311AD0, %function
func_00311AD0:
    b Pursuer_Setup
    .ltorg
.weak Kind14Model_Frame
.align 2
.type Kind14Model_Frame, %function
Kind14Model_Frame:
    b Model_Release
    .ltorg
.weak Kind14Model_Loaded
.align 2
.type Kind14Model_Loaded, %function
Kind14Model_Loaded:
    b Model_Loaded
    .ltorg
.weak func_00315C60
.align 2
.type func_00315C60, %function
func_00315C60:
    b Pursuer_Setup
    .ltorg
.weak func_00316BE0
.align 2
.type func_00316BE0, %function
func_00316BE0:
    b Pursuer_Setup
    .ltorg
.weak func_0031D820
.align 2
.type func_0031D820, %function
func_0031D820:
    b Pursuer_Setup
    .ltorg
.weak func_0031E6F0
.align 2
.type func_0031E6F0, %function
func_0031E6F0:
    b Pursuer_Setup
    .ltorg
.weak func_00320D60
.align 2
.type func_00320D60, %function
func_00320D60:
    b Model_Release
    .ltorg
.weak func_00321770
.align 2
.type func_00321770, %function
func_00321770:
    b Pursuer_Setup
    .ltorg
.weak func_0032C370
.align 2
.type func_0032C370, %function
func_0032C370:
    b Pursuer_Setup
    .ltorg
.weak func_0032CAF0
.align 2
.type func_0032CAF0, %function
func_0032CAF0:
    b Pursuer_Setup
    .ltorg
.weak func_0032CF30
.align 2
.type func_0032CF30, %function
func_0032CF30:
    b Pursuer_Setup
    .ltorg
.weak func_00330770
.align 2
.type func_00330770, %function
func_00330770:
    b Pursuer_DoorAnim
    .ltorg
.weak func_00330780
.align 2
.type func_00330780, %function
func_00330780:
    b Pursuer_Stairs
    .ltorg
.weak func_00337CE0
.align 2
.type func_00337CE0, %function
func_00337CE0:
    b CharModel_Frame
    .ltorg
.weak func_00338AE0
.align 2
.type func_00338AE0, %function
func_00338AE0:
    b CharModel_Frame
    .ltorg
.weak func_00339B40
.align 2
.type func_00339B40, %function
func_00339B40:
    b Pursuer_Setup
    .ltorg
.weak func_0033ACD0
.align 2
.type func_0033ACD0, %function
func_0033ACD0:
    b Pursuer_Setup
    .ltorg
.weak func_0033B050
.align 2
.type func_0033B050, %function
func_0033B050:
    b Pursuer_Setup
    .ltorg
.weak func_0033B320
.align 2
.type func_0033B320, %function
func_0033B320:
    b Pursuer_Setup
    .ltorg
.weak func_0033D7F0
.align 2
.type func_0033D7F0, %function
func_0033D7F0:
    b Pursuer_Setup
    .ltorg
.weak Kind18Model_Frame
.align 2
.type Kind18Model_Frame, %function
Kind18Model_Frame:
    b Model_Release
    .ltorg
.weak func_00345230
.align 2
.type func_00345230, %function
func_00345230:
    b Pursuer_Setup
    .ltorg
.weak func_00349FE0
.align 2
.type func_00349FE0, %function
func_00349FE0:
    b CharModel_Frame
    .ltorg
.weak func_00352050
.align 2
.type func_00352050, %function
func_00352050:
    b Pursuer_Setup
    .ltorg
.weak func_003543B0
.align 2
.type func_003543B0, %function
func_003543B0:
    b CharModel_Frame
    .ltorg
.weak func_0035B110
.align 2
.type func_0035B110, %function
func_0035B110:
    b Model_Release
    .ltorg
.weak func_0035B310
.align 2
.type func_0035B310, %function
func_0035B310:
    b Model_Release
    .ltorg
.weak func_003854B0
.align 2
.type func_003854B0, %function
func_003854B0:
    add r0, r0, #8
    b Items_Equipped
    .ltorg
.weak func_003A19B0
.align 2
.type func_003A19B0, %function
func_003A19B0:
    sub r0, r0, #64
    b SceneGame_SpareRoomData
    .ltorg
.weak func_003A19C0
.align 2
.type func_003A19C0, %function
func_003A19C0:
    sub r0, r0, #64
    b SceneGame_LoadSpareSlot
    .ltorg
.weak func_003A19D0
.align 2
.type func_003A19D0, %function
func_003A19D0:
    sub r0, r0, #64
    b SceneGame_PlayStart
    .ltorg
.weak func_003A19E0
.align 2
.type func_003A19E0, %function
func_003A19E0:
    sub r0, r0, #64
    b SceneGame_InPlay
    .ltorg
.weak func_003A19F0
.align 2
.type func_003A19F0, %function
func_003A19F0:
    sub r0, r0, #64
    b SceneGame_SetCreatureCount
    .ltorg
.weak func_003A1A00
.align 2
.type func_003A1A00, %function
func_003A1A00:
    sub r0, r0, #64
    b SceneGame_PlaceCreature
    .ltorg
.weak func_003A1A10
.align 2
.type func_003A1A10, %function
func_003A1A10:
    sub r0, r0, #64
    b SceneGame_Save
    .ltorg
.weak func_003A1A20
.align 2
.type func_003A1A20, %function
func_003A1A20:
    sub r0, r0, #64
    b SceneGame_SubScreenStart
    .ltorg
.weak func_003A1A30
.align 2
.type func_003A1A30, %function
func_003A1A30:
    sub r0, r0, #64
    b SceneGame_SetRoomBit
    .ltorg
.weak func_003A1A40
.align 2
.type func_003A1A40, %function
func_003A1A40:
    sub r0, r0, #64
    b SceneGame_BonusFlagCount
    .ltorg
.weak func_003A1A50
.align 2
.type func_003A1A50, %function
func_003A1A50:
    sub r0, r0, #64
    b SceneGame_BonusFlagsSet
    .ltorg
.weak func_003A1A60
.align 2
.type func_003A1A60, %function
func_003A1A60:
    sub r0, r0, #64
    b SceneGame_Busy
    .ltorg
.weak func_003A1A70
.align 2
.type func_003A1A70, %function
func_003A1A70:
    sub r0, r0, #64
    b SceneGame_EventCamRunning
    .ltorg
.weak func_003A1A80
.align 2
.type func_003A1A80, %function
func_003A1A80:
    sub r0, r0, #64
    b SceneGame_State7
    .ltorg
.weak func_003A1A90
.align 2
.type func_003A1A90, %function
func_003A1A90:
    sub r0, r0, #64
    b SceneGame_EndMusic
    .ltorg
.weak func_003A1AA0
.align 2
.type func_003A1AA0, %function
func_003A1AA0:
    sub r0, r0, #64
    b SceneGame_MusicDirector
    .ltorg
.weak func_003A1AB0
.align 2
.type func_003A1AB0, %function
func_003A1AB0:
    sub r0, r0, #64
    b SceneGame_SetFlag3
    .ltorg
.weak func_003A1AC0
.align 2
.type func_003A1AC0, %function
func_003A1AC0:
    sub r0, r0, #64
    b SceneGame_Bits4to9
    .ltorg
.weak func_003A1AD0
.align 2
.type func_003A1AD0, %function
func_003A1AD0:
    sub r0, r0, #64
    b SceneGame_RoomsNear
    .ltorg
.weak func_003A1AE0
.align 2
.type func_003A1AE0, %function
func_003A1AE0:
    sub r0, r0, #64
    b SceneGame_RandomRoomNear
    .ltorg
.weak func_003A1AF0
.align 2
.type func_003A1AF0, %function
func_003A1AF0:
    sub r0, r0, #64
    b SceneGame_RoomClosedTo
    .ltorg
.weak func_003A1B00
.align 2
.type func_003A1B00, %function
func_003A1B00:
    sub r0, r0, #64
    b SceneGame_SetRoomDoors
    .ltorg
.weak func_003A1B10
.align 2
.type func_003A1B10, %function
func_003A1B10:
    sub r0, r0, #64
    b SceneGame_UnlockRoomDoors
    .ltorg
.weak func_003A1B20
.align 2
.type func_003A1B20, %function
func_003A1B20:
    sub r0, r0, #64
    b SceneGame_LockRoomDoors
    .ltorg
.weak func_003A1B30
.align 2
.type func_003A1B30, %function
func_003A1B30:
    sub r0, r0, #64
    b SceneGame_PrepareExit
    .ltorg
.weak func_003A1B40
.align 2
.type func_003A1B40, %function
func_003A1B40:
    sub r0, r0, #64
    b SceneGame_LoadSpareRoom
    .ltorg
.weak func_003A1B50
.align 2
.type func_003A1B50, %function
func_003A1B50:
    sub r0, r0, #64
    b SceneGame_LeaveRoom
    .ltorg
.weak func_003A1B60
.align 2
.type func_003A1B60, %function
func_003A1B60:
    sub r0, r0, #64
    b SceneGame_CurrentRoom
    .ltorg
.weak func_003A1B70
.align 2
.type func_003A1B70, %function
func_003A1B70:
    sub r0, r0, #64
    b SceneGame_dtor
    .ltorg
