NOP
#PRNAME cmm_arr_ovl
#array __ovl 1 7
#arrayo leaf_t 1 3 __ovl 4
#arrayo mid_m 1 4 __ovl 0
#arrayo other_f 2 5 __ovl 0
#arrayo twist_w 3 2 __ovl 0
#arrayo twist_w_i 4 2 __ovl 2
#NUBITS 32
#NBMANT 23
#NBEXPO 8
#NUIOIN 1
#NUIOOU 1
@main #array main_keep 1 2
#SHARE main_z main_z_i
#SHARE leaf_k main_z_i
#SHARE mid_k main_z_i
#SHARE mid_s main_z_i
#SHARE other_x main_z_i
#SHARE twist_z_i main_z_i
#SHARE twist_z other_j
LOD 7
SET_V main_keep 0
LOD 2
CAL mid
OUT 0
LOD 5
CAL leaf
OUT 0
LOD 1.5
CAL other
F2I
OUT 0
LOD 3.0
P_LOD 4.0
CAL twist
SET_P main_z_i
SET main_z
F2I_M main_z
OUT 0
LOD 1
CAL mid
OUT 0
CAL count
OUT 0
CAL count
OUT 0
LOD 2
CAL lut
F_MLT 2.0
F2I
OUT 0
LOD_V main_keep 0
OUT 0
@fim JMP fim
@leaf SET leaf_k
SET_V leaf_t 0
ADD 1
SET_V leaf_t 1
LOD leaf_k
ADD 2
SET_V leaf_t 2
LOD_V leaf_t 0
P_LOD_V leaf_t 1
S_ADD
P_LOD_V leaf_t 2
S_ADD
RET
@mid SET mid_k
SET_V mid_m 0
LOD 2
MLT mid_k
SET_V mid_m 1
LOD 3
MLT mid_k
SET_V mid_m 2
LOD 4
MLT mid_k
SET_V mid_m 3
LOD mid_k
CAL leaf
SET mid_s
LOD_V mid_m 0
ADD mid_s
P_LOD_V mid_m 1
S_ADD
P_LOD_V mid_m 2
S_ADD
P_LOD_V mid_m 3
S_ADD
RET
@other SET other_x
LOD 0
SET other_j
@__Lwh1 LOD other_j
P_I2F_M other_j
F_MLT other_x
STI other_f
INC other_j
LES 4
JIZ __Lwh1
@__Lwh1end LOD_V other_f 0
P_LOD_V other_f 1
SF_ADD
P_LOD_V other_f 2
SF_ADD
P_LOD_V other_f 3
SF_ADD
P_LOD_V other_f 4
SF_ADD
RET
@twist SET_P twist_z_i
SET twist_z
SET_V twist_w 0
LOD twist_z_i
SET_V twist_w_i 0
LOD twist_z
PF_NEG_M twist_z_i
SET_V twist_w_i 1
POP
SET_V twist_w 1
LOD_V twist_w 0
P_LOD_V twist_w 1
SF_MLT
P_LOD_V twist_w_i 0
P_LOD_V twist_w_i 1
SF_MLT
SF_SU2
P_LOD_V twist_w 0
P_LOD_V twist_w_i 1
SF_MLT
P_LOD_V twist_w_i 0
P_LOD_V twist_w 1
SF_MLT
SF_ADD
RET
@count #array count_c 1 1
LOD_V count_c 0
ADD 1
SET_V count_c 0
LOD_V count_c 0
RET
#arrayd lut_tab 2 4 4 0.5 1.5 2.5 3.5
@lut LDI lut_tab
RET
