"""Original bounded animal attack/observation contracts; no guessed task IDs."""
SPANS = (
    ('SET_CONTROL_VALUE_NEXT_FRAME',0x4bd5e70,3,90,'20a8bf6d9f1f0b7096eafa216aaffc7f4f3c50bd61558194075f92823f40c2d6'),
    ('animal-player-input',0x4be3840,None,128,'dea304f691a7182ff356e36b91fae7c09208b5ffa61dc56c91cd2ca1a06eb5e5'),
    ('HAS_ENTITY_CLEAR_LOS_TO_ENTITY',0x3c0d2c0,6,138,'3fcdff53625d9e9449f949de5a8c205974bf21f0d3e593ec63250f0ffd980a0a'),
    ('animal-entity-visibility',0x3c2d500,None,123,'d4d6640cc81fc255f906309cfba5591b964e253e402cd57cb23bf1d228f12c27'),
    ('SET_ALL_NEUTRAL_RANDOM_PEDS_FLEE_THIS_FRAME',0x3e8fe80,2,90,'7eed1e09ae365df599b0fb814be9c871582fa84b36f7ba56686c6f76f1fb9e71'),
    ('animal-neutral-flee-flag',0x3e96f10,None,23,'08227fa5c5c53ec7d6a8c001fe368bd91c8a68ed2485ec7d81200906e4a23c61'),
    ('animal-flee-component',0x20a0320,None,19,'ef2b3064e748396d7aa64bdd376e213bbbd99f23718db481e7eb4c0965eea69f'),
    ('TASK_COMBAT_ANIMAL_CHARGE_PED',0x44c4780,6,125,'599485962990ac5c69246cbff3d884563713db178e9f9b0977e9832eb4991894'),
    ('GET_SCRIPT_TASK_STATUS',0x44bf470,4,95,'c0d2ac6bb6f928d85858974019a2ed43e5aa086dd6f0b1e98d2f07b54be504f0'),
    ('CLEAR_PED_TASKS',0x44bd630,4,90,'8c2b8f6a60a14ba2867a32f703bbfcb72730e48e9463737e7f5ae45f169b929e'),
    ('IS_PED_IN_MELEE_COMBAT',0x4bd0af0,2,118,'544978d8d8ef81d3abc4b92ceddb1c58b443c3748ab8166b07492541dd30dff2'),
    ('IS_PED_FLEEING',0x4bd05e0,2,100,'9f36d9d7a0f5b221f666d2e96d01569b12b8967a2f689a4fde19f620dfd077fe'),
    ('IS_PED_RESPONDING_TO_THREAT',0x4bd16b0,2,100,'363953b72a93942faeee7e00a2cfec2ca6d8702f8dc8179040a81a9e92b9e689'),
    ('IS_ENTITY_A_PED',0x3c0d880,2,93,'89ab6ecd108e9d2b030c8ba3f343e71a7dbcacd943351e07d6f4707b2443dc3d'),
    ('IS_PED_A_PLAYER',0x4bcfb50,2,93,'8c2252b335d19231fda42acc83c4f97931466c9c4cc4986db52ab4a041edf464'),
    ('GET_ENTITY_HEALTH',0x3c09f50,2,92,'32b886a96b4984443355e051fae110c72a1241c7c69538bd2218b111ab4607cd'),
    ('NETWORK_GET_ENTITY_IS_NETWORKED',0x4c14a70,2,73,'d8ef535c0db4846b7180af11e275885ec92bff2750c40432eacad7c8e0cfa305'),
    ('animal-charge-implementation',0x44eb070,None,349,'0a2ecb40e1d28d039a33388de38a6a8b815f9da5f482fcb9acb30889d8070e21'),
    ('animal-script-task-status',0x44f5070,None,178,'43bffb4c84b3563ed5cfea8accce28851e1195dc7fbdbf680cf4ae9d90b17a3a'),
    ('animal-task-id-normalizer',0x44d1860,None,12,'efe39316946d832de44ca490e04a99d8ac4721ce0cbb13d1d1e4c5d970df7ae2'),
)

SPANS += (('script-task-terminal-mask', 32278496, None, 36, '7e3b2d1cfab2d7849c71464a94cbca4560c799f117ed68e09456c22202478cc6'), ('script-task-null-observation', 32278740, None, 16, 'd3eed26fbc0db61bc50b02a842edfd7213dbb848f0fe2ee36880753338b73280'), ('script-task-null-terminal', 32278812, None, 48, '21b2b9b7d8d5408c155df56e44bec68147fdb8d2e2dd68a59c9b6dc0339bd20c'), ('script-task-status-lookup', 33016896, None, 52, '1ca6d769d6d2d7154880729e3c63e3535ebe6d7aed47e7b2f98035841be0e0fc'), ('script-task-status-publish', 20660976, None, 31, '0fb33512412ec4b0984ca7222ffb4b5e0c6d1be63a0eec84ad4d81e4b7817b2d'), ('script-task-status-normalize', 72161376, None, 12, 'efe39316946d832de44ca490e04a99d8ac4721ce0cbb13d1d1e4c5d970df7ae2'), ('script-task-status-return', 72306921, None, 37, '9e7aede7f0638e1135a33474b1bc34dd3b5151a9997e7713365e60f75f472e76'), ('script-task-registration-pending', 32277936, None, 32, '8c33fbbd4705d5793f683f5753f65b566c4e15a754432b2bfba6180ceaeb88ce'), ('script-task-lifecycle-publish', 32280171, None, 26, '39dea2183485ef3e3d646f4a6c7b5ee71eb9ed23b4a1dc2c4212f2af7fafb459'))
