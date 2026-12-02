// SPDX-FileCopyrightText: 2006-2026, Knut Reinert & Freie Universität Berlin
// SPDX-FileCopyrightText: 2016-2026, Knut Reinert & MPI für molekulare Genetik
// SPDX-License-Identifier: BSD-3-Clause

/* Concurrent processes, e.g., several applications started by a workflow, probe the same directory for write
 * permissions. With a common file name, one process could remove the file of another one, and the destructor of
 * safe_filesystem_entry failed its assertion.
 * The tests fork, so they have their own executable: When forking, no other thread may exist.
 */

#if defined(NDEBUG)
#    undef NDEBUG // The assertion in ~safe_filesystem_entry detects the race.
#endif

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <unistd.h>
#include <vector>

#include <sharg/detail/version_check.hpp>
#include <sharg/test/tmp_filename.hpp>
#include <sharg/validators.hpp>

#include <sys/wait.h>

/*!\brief Calls `function` 2000 times in each of 16 concurrent processes.
 * \details A child exits with 1 if `function` returns false or throws, and is terminated by a failed assertion.
 */
template <typename function_t>
void run_in_concurrent_processes(function_t && function)
{
    constexpr size_t number_of_processes{16u};
    constexpr size_t calls_per_process{2000u};
    std::vector<pid_t> children{};

    for (size_t i = 0; i < number_of_processes; ++i)
    {
        pid_t const pid = fork();
        ASSERT_NE(pid, -1);

        if (pid == 0) // Child: Must not return into the test framework.
        {
            try
            {
                for (size_t j = 0; j < calls_per_process; ++j)
                    if (!function())
                        std::_Exit(1);
            }
            catch (...)
            {
                std::_Exit(1);
            }
            std::_Exit(0);
        }

        children.push_back(pid);
    }

    for (pid_t const pid : children)
    {
        int status{};
        ASSERT_EQ(waitpid(pid, &status, 0), pid);
        EXPECT_TRUE(WIFEXITED(status)) << "Child " << pid << " was terminated, e.g., by a failed assertion.";
        if (WIFEXITED(status))
        {
            EXPECT_EQ(WEXITSTATUS(status), 0) << "Child " << pid << " failed.";
        }
    }
}

TEST(concurrent_processes, version_check_get_path)
{
    sharg::test::tmp_filename const tmp_file{"home"};
    std::filesystem::path const home = tmp_file.get_path();
    std::filesystem::create_directory(home);
    ASSERT_EQ(setenv(sharg::detail::version_checker::home_env_name, home.c_str(), 1), 0);

    std::filesystem::path const expected = sharg::detail::version_checker::get_path();
    ASSERT_EQ(expected, home / ".config" / "seqan");

    run_in_concurrent_processes(
        [&expected]()
        {
            return sharg::detail::version_checker::get_path() == expected;
        });

    // All probe files were removed.
    EXPECT_TRUE(std::filesystem::is_empty(expected));
}

TEST(concurrent_processes, output_directory_validator)
{
    sharg::test::tmp_filename const tmp_file{"out"};
    std::filesystem::path const dir = tmp_file.get_path();
    std::filesystem::create_directory(dir);

    run_in_concurrent_processes(
        [&dir]()
        {
            sharg::output_directory_validator{}(dir);
            return true;
        });

    // All probe files were removed.
    EXPECT_TRUE(std::filesystem::is_empty(dir));
}
