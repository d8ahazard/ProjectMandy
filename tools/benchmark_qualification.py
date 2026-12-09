"""Read-only fingerprints for this title's actual camera/heading wrappers.

Camera getters are diagnostic readback. No generic SET_CAM_* call is treated
as a gameplay-controller camera setter. Original bytes remain private.
"""
import navigation_qualification

SPANS = (
    ('GET_ENTITY_HEADING',62955216,2,127,'617dc0e5a65cb3d42220f1a9374a4391d43485561591c3d3539f68986c1928c5'),
    ('SET_ENTITY_HEADING',62995328,3,88,'df771b791df90cedcc6f8dc701b2fdcc368defbb7af219f7d2289195e8a6eb8d'),
    ('GET_GAMEPLAY_CAM_COORD',63774272,0,89,'7746c524f75376eb06789957f114cbdd558ca8d4f68c3b3fec1b97a1485d4846'),
    ('GET_GAMEPLAY_CAM_FOV',63774368,0,86,'e0ae9852b09ae06804a7321deaf943cb126d273f735d3c51903f446b8dfe8312'),
    ('GET_GAMEPLAY_CAM_RELATIVE_HEADING',63774464,0,86,'8eb69b420473ac5add98cdd9ab494650edd965c6c04f8fcadfea88a3961de658'),
    ('GET_GAMEPLAY_CAM_RELATIVE_PITCH',63774560,0,86,'7d78f938bcc6c6565519f5c7347e49fa3f74aa7317eecce8f40464b89f25b02c'),
    ('GET_GAMEPLAY_CAM_ROT',63774656,1,94,'a9a8f1acdab62732c8eb5ee35a4ad64aa8988cc40024b38e22d5a9886d49e7b3'),
    ('GET_FINAL_RENDERED_CAM_ROT',63778960,1,94,'25cc05bcb137dae6969f487098d7d24b1561ac9647641111e4b2bc871ec63177'),
    ('GET_FINAL_RENDERED_CAM_FOV',63778768,0,86,'bbfc9c03ad7ec4bcf807bccd9d135c0bf3405a81ae66cefed0fe7942e293ffe4'),
)

def verify(reader,title,table):
    return navigation_qualification.verify(reader,title,table,SPANS)
