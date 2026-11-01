import numpy as np
from scipy.linalg import solve_continuous_are

m = 0.254   # kg
l = 0.0486  # m, CoM height above axle
H = 0.155   # m
D = 0.027   # m

# --- tuning ---
U_MAX = 10
K_PWM = 0.125

# --- encoder conversion (fill in your values) ---
R_WHEEL = 0.0   # m, wheel radius
CPR     = 0     # encoder counts per wheel revolution (after quadrature/gearing)
M_PER_COUNT = 2*np.pi*R_WHEEL/CPR if CPR else 1.0

# --- extra state weights ---
X_TOL = 0.10    # m of drift you'd tolerate
V_TOL = 0.30    # m/s

g = 9.81
Ip = m*(H**2 + D**2)/12 + m*l**2
w2, b = m*g*l/Ip, m*l/Ip

A = np.array([[0,  1, 0, 0],
              [w2, 0, 0, 0],
              [0,  0, 0, 1],
              [0,  0, 0, 0]])
B = np.array([[0], [-b], [0], [1]])

Q = np.diag([1/np.deg2rad(1.8)**2, 1/0.6**2, 1/X_TOL**2, 1/V_TOL**2])
R = np.array([[1/U_MAX**2]])

P = solve_continuous_are(A, B, Q, R)
K = np.linalg.solve(R, B.T @ P)

print(f"#define K1 ({K[0,0]*K_PWM:.4f}f)")                 # theta
print(f"#define K2 ({K[0,1]*K_PWM:.4f}f)")                 # theta_dot
print(f"#define K3 ({K[0,2]*K_PWM*M_PER_COUNT:.6f}f)")     # per encoder count
print(f"#define K4 ({K[0,3]*K_PWM*M_PER_COUNT:.6f}f)")     # per count/s