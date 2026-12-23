# SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
# SPDX-License-Identifier: BSD-3-Clause
ecm_add_test(responsetest.cpp ../response.cpp
    TEST_NAME responsetest
    NAME_PREFIX "libksieve-kmanagesieve-"
    LINK_LIBRARIES Qt::Test
)
ecm_add_test(sievejobtest.cpp
    TEST_NAME sievejobtest
    NAME_PREFIX "libksieve-kmanagesieve-"
    LINK_LIBRARIES KPim6::KManageSieve Qt::Network Qt::Test
)
