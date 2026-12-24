import numpy as np
from scipy.linalg import solve_continuous_are

m = 0.254   # kg
l = 0.0486  # m, CoM height above axle
H = 0.155   # m
D = 0.050   # m

# --- tuning ---
U_MAX = 10
K_PWM = 0.125

# --- encoder conversion (fill in your values) ---
R_WHEEL = 0.03225   # m, wheel radius (measure this)
M_PER_TURN = 2*np.pi*R_WHEEL


# --- extra state weights ---
X_TOL = 0.18    #drift you'd tolerate
V_TOL = 0.05    # m/s //set to 0.4 and test again

# --- yaw ---                                          # NEW
PSI_TOL = 0.2   # rad, heading error you'd tolerate    # NEW
W_MAX = 1.0     # rad/s, max yaw rate command          # NEW
TRACK = 0.15    # m between wheel centres (MEASURE)    # NEW
V_FULL = 0.5    # m/s wheel speed at 100% duty (MEASURE)  # NEW


g = 9.81
Ip = m*(H**2 + D**2)/12 + m*l**2
w2, b = m*g*l/Ip, m*l/Ip

A = np.array([[0,  1, 0, 0, 0],                        # CHANGED
              [w2, 0, 0, 0, 0],
              [0,  0, 0, 1, 0],
              [0,  0, 0, 0, 0],
              [0,  0, 0, 0, 0]])                       # NEW: psi
B = np.array([[0, 0], [-b, 0], [0, 0], [1, 0], [0, 1]])   # CHANGED

Q = np.diag([1/np.deg2rad(1.8)**2, 1/0.6**2, 1/X_TOL**2, 1/V_TOL**2, 1/PSI_TOL**2])  # CHANGED
R = np.diag([1/U_MAX**2, 1/W_MAX**2])                  # CHANGED

P = solve_continuous_are(A, B, Q, R)
K = np.linalg.solve(R, B.T @ P)

print(f"#define K1 ({K[0,0]*K_PWM:.4f}f)")                 # theta
print(f"#define K2 ({K[0,1]*K_PWM:.4f}f)")                 # theta_dot
print(f"#define K3 ({K[0,2]*K_PWM*M_PER_TURN:.6f}f)")     # per wheel turn
print(f"#define K4 ({K[0,3]*K_PWM*M_PER_TURN:.6f}f)")     # per turn/s
print(f"#define K5 ({K[1,4]*TRACK/(2*V_FULL):.6f}f)")     # NEW: duty per rad of yaw